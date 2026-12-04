#include "app/app.hpp"

#include "app/config_loader.hpp"
#include "app/env.hpp"

#include "brain/orchestrator.hpp"
#include "channel_tg/tg_channel.hpp"
#include "core/channel/events.hpp"
#include "telemetry/logger.hpp"
#include "telemetry/metrics.hpp"

#include <aw/tpl/threading/tasks/spawn.hpp>
#include <aw/tobus/event_bus.hpp>
#include <aw/tobus/transports/in_process_bus.hpp>

#include <atomic>
#include <chrono>
#include <csignal>
#include <exception>
#include <span>
#include <string>
#include <thread>
#include <vector>

#ifndef _WIN32
#include <signal.h> // NOLINT(hicpp-deprecated-headers,modernize-deprecated-headers)
#endif

namespace tel = aw::smlq_sfw::telemetry;

namespace {

constexpr int kExitConfig = 1;
constexpr int kExitChannelTerminated = 2;
constexpr int kExitFatal = 3;

/* A plain lock-free atomic is signal-safe and visible to ThreadSanitizer; volatile sig_atomic_t is not instrumented. */
std::atomic<int> g_signal_number{0}; // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)
static_assert(std::atomic<int>::is_always_lock_free, "on_signal may only use lock-free atomics");

void on_signal(int sig) noexcept {
    g_signal_number.store(sig, std::memory_order_relaxed);
}

#ifdef _WIN32
void install_signal_handlers() {
    std::signal(SIGINT, on_signal);  // NOLINT(cert-err33-c)
    std::signal(SIGTERM, on_signal); // NOLINT(cert-err33-c)
}
#else
struct sigaction_state {
    struct sigaction old_int{};
    struct sigaction old_term{};
};

sigaction_state install_signal_handlers() {
    struct sigaction action{};
    action.sa_handler = on_signal;
    sigemptyset(&action.sa_mask);
    action.sa_flags = SA_RESETHAND;
    sigaction_state old;
    sigaction(SIGINT, &action, &old.old_int);
    sigaction(SIGTERM, &action, &old.old_term);
    return old;
}

void restore_default_signal_handlers() noexcept {
    struct sigaction action{};
    action.sa_handler = SIG_DFL;
    sigemptyset(&action.sa_mask);
    sigaction(SIGINT, &action, nullptr);
    sigaction(SIGTERM, &action, nullptr);
}

void restore_signal_handlers(const sigaction_state& old) noexcept {
    sigaction(SIGINT, &old.old_int, nullptr);
    sigaction(SIGTERM, &old.old_term, nullptr);
}
#endif

std::string describe(const std::exception_ptr& ep) {
    try {
        std::rethrow_exception(ep);
    } catch (const std::exception& e) {
        return e.what();
    } catch (...) {
        return "non-std exception";
    }
}

class SignalStopSource final : public aw::smlq_sfw::app::StopSource {
public:
    [[nodiscard]] bool stop_requested() const noexcept override {
        return requested_.load(std::memory_order_acquire) || g_signal_number.load(std::memory_order_relaxed) != 0;
    }

    void request_stop() noexcept override { requested_.store(true, std::memory_order_release); }

    [[nodiscard]] int signal_number() const noexcept override {
        return g_signal_number.load(std::memory_order_relaxed);
    }

    void reset_to_defaults() const noexcept {
#ifdef _WIN32
        std::signal(SIGINT, SIG_DFL);  // NOLINT(cert-err33-c)
        std::signal(SIGTERM, SIG_DFL); // NOLINT(cert-err33-c)
#else
        restore_default_signal_handlers();
#endif
    }

private:
    std::atomic<bool> requested_{false};
};

} // namespace

namespace aw::smlq_sfw::app {

int run_configured(const core::Config& config, ChannelFactory channel_factory, StopSource& stop_source) {
    std::atomic<int> exit_code{0};
    telemetry::Logger::SetLevel(parse_log_level(config.log_level));
    tel::Info("app: starting smlq_sfw log_level={}", config.log_level);

    /* Resolved configuration at Debug for reproducibility. Secrets (api_hash, phone) are never logged. */
    const auto& tg = config.telegram;
    tel::Debug("config: telegram api_id={} husband_user_id={} tdlib_db_path='{}' enabled={}", tg.api_id,
               tg.husband_user_id, tg.tdlib_db_path, tg.enabled);
    tel::Debug("config: rates contact={}/{} husband={}/{} outbound={}/{}", tg.contact_rate.burst,
               tg.contact_rate.refill_per_sec, tg.husband_rate.burst, tg.husband_rate.refill_per_sec,
               tg.outbound_rate.burst, tg.outbound_rate.refill_per_sec);
    tel::Debug("config: llm='{}' tts='{}' image='{}' storage='{}' telemetry={} metrics_bind='{}'", config.llm.endpoint,
               config.tts.endpoint, config.image.endpoint, config.storage.path, config.telemetry_enabled,
               config.metrics_bind);

    std::shared_ptr<core::ITelemetry> telemetry = std::make_shared<core::ITelemetry>();
    if (config.telemetry_enabled) {
        auto metrics = telemetry::Telemetry::create(config.metrics_bind);
        if (!metrics) {
            tel::Critical("app: telemetry init failed [{}]: {}", metrics.error().code_name(), metrics.error().message);
            return kExitConfig;
        }
        telemetry = std::move(*metrics);
    } else {
        tel::Warn("app: telemetry_enabled=false — no /metrics or /health endpoint, container health check will fail");
    }

    aw::tobus::EventBusConfig bus_cfg;
    bus_cfg.on_error = [](std::exception_ptr ep) {
        if (ep) tel::Error("app: bus handler error: {}", describe(ep));
    };
    auto bus = std::make_shared<aw::tobus::InProcessBus>(bus_cfg);
    std::vector<aw::tobus::Subscription> subs;
    auto channel = channel_factory(bus, config.telegram, telemetry);
    if (!channel) {
        tel::Critical("app: channel factory returned null");
        return kExitFatal;
    }

    subs.push_back(bus->subscribe<core::channel::SendMessageCommand>(
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines)
        [&channel](core::channel::SendMessageCommand cmd) -> aw::tpl::threading::tasks::Task<void> {
            tel::Debug("app: SendMessageCommand trace={} chat={}", cmd.trace_id, cmd.message.chat_id);
            co_await channel->send(std::move(cmd.message), std::move(cmd.trace_id));
        }));
    subs.push_back(bus->subscribe<core::channel::SendTypingCommand>(
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines)
        [&channel](core::channel::SendTypingCommand cmd) -> aw::tpl::threading::tasks::Task<void> {
            tel::Trace("app: SendTypingCommand trace={} chat={}", cmd.trace_id, cmd.chat_id);
            co_await channel->send_typing(cmd.chat_id, std::move(cmd.trace_id));
        }));
    subs.push_back(bus->subscribe<core::channel::ChannelErrorEvent>(
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines)
        [&exit_code, &stop_source](core::channel::ChannelErrorEvent evt) -> aw::tpl::threading::tasks::Task<void> {
            tel::Critical("app: channel terminated error_code={}: {} — shutting down", static_cast<int>(evt.code),
                          evt.message);
            int expected = 0;
            exit_code.compare_exchange_strong(expected, kExitChannelTerminated);
            stop_source.request_stop();
            co_return;
        }));

    auto brain = std::make_unique<brain::Orchestrator>(bus, telemetry);
    brain->start();
    std::atomic<bool> start_failed{false};
    aw::tpl::threading::tasks::co_spawn(channel->start(),
                                        [&exit_code, &start_failed, &stop_source](std::exception_ptr ep) {
                                            if (!ep) return;
                                            start_failed.store(true, std::memory_order_release);
                                            exit_code.store(kExitFatal, std::memory_order_release);
                                            stop_source.request_stop();
                                            tel::Critical("app: channel start failed: {}", describe(ep));
                                        });

    tel::Info("app: running — Ctrl+C to stop");
    while (!stop_source.stop_requested() && !start_failed.load(std::memory_order_acquire)) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    if (auto* signal_source = dynamic_cast<SignalStopSource*>(&stop_source); signal_source != nullptr) {
        const auto sig = signal_source->signal_number();
        if (sig != 0) {
            signal_source->reset_to_defaults();
            tel::Info("app: signal {} received, initiating shutdown", sig);
        }
    }
    tel::Info("app: shutdown initiated");
    brain->stop();
    stop_source.brain_stopped();
    channel->stop().wait();
    tel::Info("app: shutdown complete");
    return exit_code.load(std::memory_order_acquire);
}

int run_with_signals(const core::Config& config, ChannelFactory channel_factory) {
    g_signal_number.store(0, std::memory_order_relaxed);
#ifndef _WIN32
    const auto old_handlers = install_signal_handlers();
#else
    install_signal_handlers();
#endif
    int code = kExitFatal;
    try {
        SignalStopSource stop_source;
        code = run_configured(config, std::move(channel_factory), stop_source);
    } catch (const std::exception& e) {
        tel::Critical("app: fatal error: {}", e.what());
    } catch (...) {
        tel::Critical("app: fatal error: non-std exception");
    }
#ifndef _WIN32
    restore_signal_handlers(old_handlers);
#else
    std::signal(SIGINT, SIG_DFL);  // NOLINT(cert-err33-c)
    std::signal(SIGTERM, SIG_DFL); // NOLINT(cert-err33-c)
#endif
    return code;
}

int run(int /*argc*/, std::span<char*> argv) {
    int code = kExitFatal;
    try {
        telemetry::Logger::Init("smlq_sfw");
        auto cfg = load_config(argv);
        if (!cfg) {
            tel::Critical("app: config error [{}]: {}", cfg.error().code_name(), cfg.error().message);
            code = kExitConfig;
        } else {
            code = run_with_signals(*cfg, channel_tg::create_channel);
        }
    } catch (const std::exception& e) {
        tel::Critical("app: fatal error: {}", e.what());
    } catch (...) {
        tel::Critical("app: fatal error: non-std exception");
    }
    tel::Logger::Shutdown();
    return code;
}

} // namespace aw::smlq_sfw::app
