#include "app/app.hpp"

#include "app/config_loader.hpp"
#include "app/env.hpp"

#include "brain/orchestrator.hpp"
#include "channel_tg/tg_channel.hpp"
#include "core/channel/events.hpp"
#include "core/config.hpp"
#include "core/telemetry/itelemetry.hpp"
#include "telemetry/logger.hpp"
#include "telemetry/metrics.hpp"

#include <aw/tpl/threading/tasks/spawn.hpp>
#include <aw/tobus/event_bus.hpp>
#include <aw/tobus/transports/in_process_bus.hpp>

#include <atomic>
#include <csignal>
#include <exception>
#include <span>
#include <string>
#include <thread>
#include <vector>

namespace tel = aw::smlq_sfw::telemetry;

namespace {

std::atomic<bool> g_shutdown_requested{false}; // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)
/* Process exit status: 0 only for a requested shutdown. Documented in README.md ("Exit codes"). */
std::atomic<int> g_exit_code{0};          // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)
constexpr int kExitConfig = 1;            /* bad config, unusable metrics_bind */
constexpr int kExitChannelTerminated = 2; /* channel died on its own (logout, TDLib closed) */
constexpr int kExitFatal = 3;             /* start-up failure or unexpected exception */

/* First fatal cause wins: a later, consequential failure must not overwrite the root cause's code. */
void request_fatal_shutdown(int code) {
    int expected = 0;
    g_exit_code.compare_exchange_strong(expected, code);
    g_shutdown_requested = true;
}

/* Library callbacks hand over exception_ptrs; anything not derived from std::exception must still be reported. */
std::string describe(const std::exception_ptr& ep) {
    try {
        std::rethrow_exception(ep);
    } catch (const std::exception& e) {
        return e.what();
    } catch (...) {
        return "non-std exception";
    }
}

void on_signal(int sig) {
    tel::Info("app: signal {} received, initiating shutdown", sig);
    g_shutdown_requested = true;
}

} // namespace

namespace aw::smlq_sfw::app {

namespace {

int run_impl(std::span<char*> argv) {
    /* Process-wide flags: reset so run() can be called again (tests) without inheriting a previous outcome. */
    g_exit_code = 0;
    g_shutdown_requested = false;
    tel::Logger::Init("smlq_sfw");

    /* Fail fast: a bad config must never reach the channel with silent defaults. */
    auto cfg = load_config(argv);
    if (!cfg) {
        tel::Critical("app: config error [{}]: {}", cfg.error().code_name(), cfg.error().message);
        return kExitConfig;
    }
    tel::Logger::SetLevel(parse_log_level(cfg->log_level));
    tel::Info("app: starting smlq_sfw log_level={}", cfg->log_level);
    const auto& tg_cfg = cfg->telegram;

    /* Created before channel and brain, destroyed after them: they hold it by shared_ptr and report until stop.
       A bind failure is fatal: a process that cannot be health-checked must not run as healthy. */
    std::shared_ptr<core::ITelemetry> telemetry = std::make_shared<core::ITelemetry>();
    if (cfg->telemetry_enabled) {
        auto metrics = telemetry::Telemetry::create(cfg->metrics_bind);
        if (!metrics) {
            tel::Critical("app: telemetry init failed [{}]: {}", metrics.error().code_name(), metrics.error().message);
            return kExitConfig;
        }
        telemetry = std::move(*metrics);
    } else {
        tel::Warn("app: telemetry_enabled=false — no /metrics or /health endpoint, container health check will fail");
    }

    std::signal(SIGINT, on_signal);  // NOLINT(cert-err33-c)
    std::signal(SIGTERM, on_signal); // NOLINT(cert-err33-c)

    /* Event bus — all domains communicate through this */
    aw::tobus::EventBusConfig bus_cfg;
    bus_cfg.on_error = [](std::exception_ptr ep) {
        if (ep) tel::Error("app: bus handler error: {}", describe(ep));
    };
    auto bus = std::make_shared<aw::tobus::InProcessBus>(bus_cfg);
    tel::Debug("app: event bus created transport={}", bus->transport_name());

    tel::Info("app: rate limits contact={}/{} husband={}/{} outbound={}/{} (burst/refill_per_sec)",
              tg_cfg.contact_rate.burst, tg_cfg.contact_rate.refill_per_sec, tg_cfg.husband_rate.burst,
              tg_cfg.husband_rate.refill_per_sec, tg_cfg.outbound_rate.burst, tg_cfg.outbound_rate.refill_per_sec);

    auto channel = channel_tg::create_channel(bus, tg_cfg, telemetry);

    /* Wire bus → channel for outgoing commands.
       channel is captured by ref: it is destroyed after subs are cleared, so lifetime is safe. */
    std::vector<aw::tobus::Subscription> subs;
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

    /* A dead channel never recovers: exit non-zero so the supervisor (restart policy) takes over. */
    subs.push_back(bus->subscribe<core::channel::ChannelErrorEvent>(
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines)
        [](core::channel::ChannelErrorEvent evt) -> aw::tpl::threading::tasks::Task<void> {
            tel::Critical("app: channel terminated error_code={}: {} — shutting down", static_cast<int>(evt.code),
                          evt.message);
            request_fatal_shutdown(kExitChannelTerminated);
            co_return;
        }));

    /* Brain orchestrator */
    auto brain = std::make_unique<brain::Orchestrator>(bus, telemetry);
    brain->start();

    /* Start channel (fires receive_loop) */
    aw::tpl::threading::tasks::co_spawn(channel->start(), [](std::exception_ptr ep) {
        if (!ep) return;
        tel::Critical("app: channel start failed: {}", describe(ep));
        request_fatal_shutdown(kExitFatal);
    });

    tel::Info("app: running — Ctrl+C to stop");

    /* Poll shutdown flag; real async main would use co_await here */
    while (!g_shutdown_requested) {
        using namespace std::chrono_literals;
        std::this_thread::sleep_for(100ms); // NOLINT(cppcoreguidelines-avoid-magic-numbers)
    }

    /* Graceful shutdown — order matters: Brain::stop() unsubscribes, cancels in-flight echo tasks and
       blocks until they finished, so nothing publishes or logs afterwards; then Channel (flushes receive
       thread and bus). Only after that are brain/subs/channel/bus destroyed and the logger shut down. */
    tel::Info("app: shutdown initiated");
    brain->stop();

    /* Wait for channel to stop synchronously — stop() joins receive_thread_ */
    channel->stop().wait();

    tel::Info("app: shutdown complete");
    return g_exit_code;
}

} // namespace

/* Top-level boundary: whatever escapes the body is logged at Critical and flushed, never std::terminate.
   The logger is shut down last: after run_impl's locals (channel, brain, bus) are destroyed, because their
   destructors still log, and after the signal handlers are back to their defaults, because the handler logs. */
int run(int /*argc*/, std::span<char*> argv) {
    int code = kExitFatal;
    try {
        code = run_impl(argv);
    } catch (const std::exception& e) {
        tel::Critical("app: fatal error: {}", e.what());
    } catch (...) {
        tel::Critical("app: fatal error: non-std exception");
    }
    std::signal(SIGINT, SIG_DFL);  // NOLINT(cert-err33-c)
    std::signal(SIGTERM, SIG_DFL); // NOLINT(cert-err33-c)
    tel::Logger::Shutdown();
    return code;
}

} // namespace aw::smlq_sfw::app
