/** @file runtime.cpp The runtime: the configured graph and its lifecycle, with no argv, no logger setup and no
    exit side effect. app.cpp's run() is the CLI bootstrap around it; another host calls run_configured() directly. */

#include "app/runtime.hpp"

#include "brain/orchestrator.hpp"
#include "channel_tg/tg_channel.hpp"
#include "core/events/channel.hpp"
#include "llm/http_transport.hpp"
#include "llm/llama_client.hpp"
#include "platform/signal.hpp"
#include "smlq_sfw/build_info.hpp"
#include "telemetry/logger.hpp"
#include "telemetry/metrics.hpp"

#include <aw/tpl/threading/tasks/spawn.hpp>
#include <aw/tpl/threading/tasks/task_group.hpp>
#include <aw/tobus/event_bus.hpp>
#include <aw/tobus/transports/in_process_bus.hpp>

#include <atomic>
#include <chrono>
#include <exception>
#include <memory>
#include <string>
#include <thread>

namespace tel = aw::smlq_sfw::telemetry;

namespace {

/* A signal handler is a plain function pointer, so it cannot capture: the run that owns the stop source publishes
   the one atomic it writes through this slot. Both are lock-free plain atomics, which is the only thing a handler
   may touch — it runs on the signal stack, where allocating, locking or logging is undefined behaviour — and
   ThreadSanitizer sees them, unlike volatile sig_atomic_t. */
std::atomic<std::atomic<int>*> g_signal_slot{nullptr}; // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)
static_assert(std::atomic<std::atomic<int>*>::is_always_lock_free, "on_signal may only use lock-free atomics");

void on_signal(int sig) noexcept {
    if (auto* slot = g_signal_slot.load(std::memory_order_relaxed)) {
        slot->store(sig, std::memory_order_relaxed);
    }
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

/* The production stop source: the host's request and the signal number both live in this object, so a run starts
   from "no signal" without clearing process state and cannot read the previous run's. Only the active run's slot is
   installed, and only while its handlers are installed. */
class SignalStopSource final : public aw::smlq_sfw::app::StopSource {
public:
    SignalStopSource() noexcept { g_signal_slot.store(&signal_number_, std::memory_order_release); }
    ~SignalStopSource() override { g_signal_slot.store(nullptr, std::memory_order_release); }
    SignalStopSource(const SignalStopSource&) = delete;
    SignalStopSource& operator=(const SignalStopSource&) = delete;

    [[nodiscard]] bool stop_requested() const noexcept override {
        return requested_.load(std::memory_order_acquire) || signal_number_.load(std::memory_order_relaxed) != 0;
    }

    void request_stop() noexcept override { requested_.store(true, std::memory_order_release); }

    [[nodiscard]] int signal_number() const noexcept override { return signal_number_.load(std::memory_order_relaxed); }

private:
    std::atomic<bool> requested_{false};
    std::atomic<int> signal_number_{0};
};

} // namespace

namespace aw::smlq_sfw::app {

int run_configured(const core::Config& config, ChannelFactory channel_factory, StopSource& stop_source) {
    /* validate_config() has already rejected an unrecognised level by name; a missing value here would mean the
       config bypassed validation, which is a programming error rather than an operator one. */
    const auto level = core::parse_log_level(config.logging.level);
    if (!level) {
        tel::Critical("app: logging.level '{}' is not a level; the config was not validated", config.logging.level);
        return kExitConfig;
    }
    telemetry::Logger::SetLevel(*level);
    /* Version and revision first: a shipped log is mapped to its source revision by this line. */
    tel::Info("app: starting smlq_sfw version={} revision={} log_level={}", build::kVersion, build::kGitRevision,
              core::log_level_name(*level));

    /* Resolved configuration at Debug for reproducibility. Secrets (api_hash, phone, proxy, tdlib_db_key) are never
       logged; the proxy, when set, is named as server:port (kind) by the channel that opens it. */
    const auto& tg = config.telegram;
    tel::Debug("config: telegram api_id={} husband_user_id={} tdlib_db_path='{}' auth_max_attempts={} "
               "connect_timeout_sec={} connect_attempts={} receive_failure_limit={} phone={}",
               tg.api_id, tg.husband_user_id, tg.tdlib_db_path, tg.auth_max_attempts, tg.connect_timeout_sec,
               tg.connect_attempts, tg.receive_failure_limit, tg.phone.empty() ? "unset" : "set");
    tel::Debug("config: rates contact={}/{} husband={}/{} message={}/{} outbound={}/{}", tg.contact_rate.burst,
               tg.contact_rate.refill_per_sec, tg.husband_rate.burst, tg.husband_rate.refill_per_sec,
               tg.message_rate.burst, tg.message_rate.refill_per_sec, tg.outbound_rate.burst,
               tg.outbound_rate.refill_per_sec);
    /* The two addresses are checked types: printing str() cannot print a password somebody put in a URL. */
    tel::Debug("config: logging.file='{}' max_size_mb={} max_files={} telemetry={} metrics_bind='{}'",
               config.logging.file, config.logging.max_size_mb, config.logging.max_files, config.telemetry_enabled,
               config.metrics_bind.str());
    tel::Debug("config: llm.endpoint='{}' model='{}' system_prompt_bytes={} use_mock={} http_mock.endpoint='{}'",
               config.llm.endpoint.str(), config.llm.model, config.llm.system_prompt.size(), config.llm.use_mock,
               config.http_mock.endpoint.str());
    if (config.llm.use_mock) {
        tel::Warn("app: llm.use_mock=true — replies come from the WireMock double at '{}', not from a model",
                  config.http_mock.endpoint.str());
    }

    std::shared_ptr<core::ITelemetry> telemetry = std::make_shared<core::ITelemetry>();
    if (config.telemetry_enabled) {
        auto metrics = telemetry::Telemetry::create(config.metrics_bind.str());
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

    /* What the two asynchronous callbacks below report. They run on pool threads, and neither this frame nor
       run_configured's stack may be read from there once it returns, so the state is heap-owned and both capture a
       shared_ptr to it. stop_source itself is the host's, which must outlive the call (runtime.hpp). */
    struct RunState {
        explicit RunState(StopSource& source)
            : stop_source(&source) {}

        std::atomic<int> exit_code{0};
        std::atomic<bool> start_failed{false};
        StopSource* stop_source;
    };
    auto state = std::make_shared<RunState>(stop_source);

    /* The channel subscribes to the outbound commands itself; the composition root only owns the process-level
       reaction to a dead channel. */
    auto error_sub = bus->subscribe<core::channel::ChannelErrorEvent>(
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines) — never suspends
        [state](core::channel::ChannelErrorEvent evt) -> aw::tpl::threading::tasks::Task<void> {
            tel::Critical("app: channel terminated trace_id={} error_code={}: {} — shutting down", evt.trace_id,
                          static_cast<int>(evt.code), evt.message);
            int expected = 0;
            state->exit_code.compare_exchange_strong(expected, kExitChannelTerminated);
            state->stop_source->request_stop();
            co_return;
        });

    /* The reply path: the LLM client is the one collaborator the composition root picks for Brain (it depends on
       core::llm::ILLMClient, never on libcurl). libcurl failing to start is a configuration fault, not a crash. */
    auto transport = infra::llm::make_curl_transport();
    if (!transport) {
        tel::Critical("app: libcurl could not be initialised");
        return kExitConfig;
    }
    infra::llm::LlamaClientOptions llm_options;
    llm_options.endpoint = config.llm.use_mock ? config.http_mock.endpoint.str() : config.llm.endpoint.str();
    llm_options.model = config.llm.model;
    auto orchestrator = brain::create_orchestrator(
        bus, telemetry, std::make_shared<infra::llm::LlamaClient>(std::move(transport), std::move(llm_options)),
        config.llm.system_prompt, config.telegram.husband_user_id);
    orchestrator->start();
    /* The start guard is a detached task on a pool thread, so it is tracked: the run waits for it below, and its
       error handler captures the run state rather than this frame. */
    aw::tpl::threading::tasks::TaskGroup start_guard;
    aw::tpl::threading::tasks::co_spawn(start_guard, channel->start(), [state](std::exception_ptr ep) {
        if (!ep) return;
        state->start_failed.store(true, std::memory_order_release);
        state->exit_code.store(kExitFatal, std::memory_order_release);
        state->stop_source->request_stop();
        tel::Critical("app: channel start failed: {}", describe(ep));
    });

    tel::Info("app: running — Ctrl+C to stop");
    while (!stop_source.stop_requested() && !state->start_failed.load(std::memory_order_acquire)) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    /* A signal ends the loop: put the default disposition back first, so a second Ctrl+C during the shutdown
     * below terminates the process instead of waiting for a handler that has already done its job. */
    if (stop_source.signal_number() != 0) {
        platform::reset_signal_handlers_to_default();
        tel::Info("app: signal {} received, initiating shutdown", stop_source.signal_number());
    }
    tel::Info("app: shutdown initiated");
    /* The order is the point, and each step depends on the one before: the channel stops adding to the bus, so
       Brain can stop without a later event going unhandled; Brain's stop() joins its handlers and delivers what they
       published on the way out; the drain is the root's own quiescence point, so no command delivery is in flight
       when the channel tears down. The channel's stop() then settles pending sends, closes TDLib and destroys the
       client, each bounded and logged. */
    channel->stop_accepting();
    orchestrator->stop();
    stop_source.brain_stopped();
    bus->drain().wait();
    tel::Info("app: bus drained");
    channel->stop().wait();
    /* A start() that was still in flight may only now fail, and its handler writes the run state: waiting for the
       guard is what keeps it off a frame that is going away. It is normally finished long before. */
    start_guard.wait();
    /* No publisher is left at this point — Brain joined its handlers and the receive thread is joined — so this is
       the root's last word: every delivery spawned during the teardown has run, including a terminal event that beat
       the channel's close. Only then is the subscription dropped and the frame free to die. */
    bus->drain().wait();
    error_sub.cancel();
    tel::Info("app: shutdown complete");
    return state->exit_code.load(std::memory_order_acquire);
}

int run_with_signals(const core::Config& config, ChannelFactory channel_factory) {
    int code = kExitFatal;
    try {
        /* Declared before the handler guard so it dies after it: the slot is cleared before the source is gone and
           the handlers are already back to default, so a signal never reaches a dead object. */
        SignalStopSource stop_source;
        /* The guard restores the previous handlers on every exit path, including the exceptions caught below. */
        const platform::ScopedSignalHandlers signal_handlers{on_signal};
        code = run_configured(config, std::move(channel_factory), stop_source);
    } catch (const std::exception& e) {
        tel::Critical("app: fatal error: {}", e.what());
    } catch (...) {
        tel::Critical("app: fatal error: non-std exception");
    }
    return code;
}

} // namespace aw::smlq_sfw::app
