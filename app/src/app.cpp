#include "app/app.hpp"

#include "app/cli.hpp"
#include "app/config_loader.hpp"
#include "app/env.hpp"

#include "brain/orchestrator.hpp"
#include "channel_tg/tg_channel.hpp"
#include "core/channel/events.hpp"
#include "platform/signal.hpp"
#include "telemetry/logger.hpp"
#include "telemetry/metrics.hpp"

#include <aw/tpl/threading/tasks/async_sleep.hpp>
#include <aw/tpl/threading/tasks/spawn.hpp>
#include <aw/tobus/event_bus.hpp>
#include <aw/tobus/transports/in_process_bus.hpp>

#include <fmt/core.h>

#include <atomic>
#include <chrono>
#include <exception>
#include <span>
#include <string>
#include <thread>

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

private:
    std::atomic<bool> requested_{false};
};

} // namespace

namespace aw::smlq_sfw::app {

int run_configured(const core::Config& config, ChannelFactory channel_factory, StopSource& stop_source) {
    std::atomic<int> exit_code{0};
    /* validate_config() has already rejected an unrecognised level by name; a missing value here would mean the
       config bypassed validation, which is a programming error rather than an operator one. */
    const auto level = core::parse_log_level(config.log_level);
    if (!level) {
        tel::Critical("app: log_level '{}' is not a level; the config was not validated", config.log_level);
        return kExitConfig;
    }
    telemetry::Logger::SetLevel(*level);
    tel::Info("app: starting smlq_sfw log_level={}", core::log_level_name(*level));

    /* Resolved configuration at Debug for reproducibility. Secrets (api_hash, phone) are never logged. */
    const auto& tg = config.telegram;
    tel::Debug("config: telegram api_id={} husband_user_id={} tdlib_db_path='{}' enabled={}", tg.api_id,
               tg.husband_user_id, tg.tdlib_db_path, tg.enabled);
    tel::Debug("config: rates contact={}/{} husband={}/{} message={}/{} outbound={}/{}", tg.contact_rate.burst,
               tg.contact_rate.refill_per_sec, tg.husband_rate.burst, tg.husband_rate.refill_per_sec,
               tg.message_rate.burst, tg.message_rate.refill_per_sec, tg.outbound_rate.burst,
               tg.outbound_rate.refill_per_sec);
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
    auto channel = channel_factory(bus, config.telegram, telemetry);
    if (!channel) {
        tel::Critical("app: channel factory returned null");
        return kExitFatal;
    }

    /* The channel subscribes to the outbound commands itself; the composition root only owns the process-level
       reaction to a dead channel. */
    auto error_sub = bus->subscribe<core::channel::ChannelErrorEvent>(
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines)
        [&exit_code, &stop_source](core::channel::ChannelErrorEvent evt) -> aw::tpl::threading::tasks::Task<void> {
            tel::Critical("app: channel terminated error_code={}: {} — shutting down", static_cast<int>(evt.code),
                          evt.message);
            int expected = 0;
            exit_code.compare_exchange_strong(expected, kExitChannelTerminated);
            stop_source.request_stop();
            co_return;
        });

    auto brain =
        std::make_unique<brain::Orchestrator>(bus, telemetry, std::make_shared<brain::NaturalEchoDelay>(),
                                              [](std::chrono::milliseconds d, aw::tpl::threading::CancellationToken t) {
                                                  return aw::tpl::threading::tasks::async_sleep(d, t);
                                              });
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

    /* A signal ends the loop: put the default disposition back first, so a second Ctrl+C during the shutdown
     * below terminates the process instead of waiting for a handler that has already done its job. */
    if (stop_source.signal_number() != 0) {
        platform::reset_signal_handlers_to_default();
        tel::Info("app: signal {} received, initiating shutdown", stop_source.signal_number());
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
    /* The guard restores the previous handlers on every exit path, including the exceptions caught below. */
    const platform::ScopedSignalHandlers signal_handlers{on_signal};
    int code = kExitFatal;
    try {
        SignalStopSource stop_source;
        code = run_configured(config, std::move(channel_factory), stop_source);
    } catch (const std::exception& e) {
        tel::Critical("app: fatal error: {}", e.what());
    } catch (...) {
        tel::Critical("app: fatal error: non-std exception");
    }
    return code;
}

int run(int /*argc*/, std::span<char*> argv) {
    /* --version / --help need neither the logger nor a config: answer and leave before anything is initialised. */
    if (auto text = cli_text(argv)) {
        fmt::print("{}\n", *text);
        return 0;
    }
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
