#include "app/app.hpp"

#include "brain/orchestrator.hpp"
#include "channel_tg/tg_channel.hpp"
#include "core/channel/events.hpp"
#include "core/config.hpp"
#include "telemetry/logger.hpp"

#include <aw/tpl/threading/tasks/spawn.hpp>
#include <aw/tobus/event_bus.hpp>
#include <aw/tobus/transports/in_process_bus.hpp>

#include <atomic>
#include <cstdlib>
#include <csignal>
#include <span>
#include <thread>
#include <vector>

namespace tel = aw::smlq_sfw::telemetry;

namespace {

std::atomic<bool> g_shutdown_requested{false}; // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

void on_signal(int sig) {
    tel::Info("app: signal {} received, initiating shutdown", sig);
    g_shutdown_requested = true;
}

/* Get env var or return fallback */
std::string get_env_or(const char* key, const char* fallback) {
    const char* val = std::getenv(key); // NOLINT(concurrency-mt-unsafe)
    return (val != nullptr) ? val : fallback;
}

int get_env_int_or(const char* key, int fallback) {
    const char* val = std::getenv(key); // NOLINT(concurrency-mt-unsafe)
    if (val == nullptr) return fallback;
    try {
        return std::stoi(val);
    } catch (...) {
        return fallback;
    }
}

} // namespace

namespace aw::smlq_sfw::app {

int run(int /*argc*/, std::span<char*> /*argv*/) {
    tel::Logger::Init("smlq_sfw");

    /* Set log level from env: TRACE, DEBUG, INFO (default), WARN, ERROR, CRITICAL */
    auto level_str = get_env_or("LOG_LEVEL", "INFO");
    if (level_str == "TRACE") {
        tel::Logger::SetLevel(tel::LogLevel::Trace);
    } else if (level_str == "DEBUG") {
        tel::Logger::SetLevel(tel::LogLevel::Debug);
    } else if (level_str == "WARN") {
        tel::Logger::SetLevel(tel::LogLevel::Warn);
    } else if (level_str == "ERROR") {
        tel::Logger::SetLevel(tel::LogLevel::Error);
    } else if (level_str == "CRITICAL") {
        tel::Logger::SetLevel(tel::LogLevel::Critical);
    } else {
        tel::Logger::SetLevel(tel::LogLevel::Info);
    }

    tel::Info("app: starting smlq_sfw log_level={}", level_str);

    std::signal(SIGINT, on_signal);  // NOLINT(cert-err33-c)
    std::signal(SIGTERM, on_signal); // NOLINT(cert-err33-c)

    /* Event bus — all domains communicate through this */
    aw::tobus::EventBusConfig bus_cfg;
    bus_cfg.on_error = [](std::exception_ptr ep) {
        try {
            if (ep) std::rethrow_exception(ep);
        } catch (const std::exception& e) {
            tel::Error("app: bus handler error: {}", e.what());
        }
    };
    auto bus = std::make_shared<aw::tobus::InProcessBus>(bus_cfg);
    tel::Debug("app: event bus created transport={}", bus->transport_name());

    /* Telegram channel — credentials from environment */
    core::TelegramConfig tg_cfg;
    tg_cfg.api_id = get_env_int_or("TG_API_ID", 0);
    tg_cfg.api_hash = get_env_or("TG_API_HASH", "");
    tg_cfg.tdlib_db_path = get_env_or("TDLIB_DATABASE_DIR", "data/tdlib_db");
    tg_cfg.husband_user_id = get_env_int_or("TG_HUSBAND_ID", 0);

    auto channel = channel_tg::create_channel(bus, tg_cfg);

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

    /* Brain orchestrator */
    auto brain = std::make_unique<brain::Orchestrator>(bus);
    brain->start();

    /* Start channel (fires receive_loop) */
    aw::tpl::threading::tasks::co_spawn(channel->start(), [](std::exception_ptr ep) {
        if (ep) {
            try {
                std::rethrow_exception(ep);
            } catch (const std::exception& e) {
                tel::Critical("app: channel start failed: {}", e.what());
                g_shutdown_requested = true;
            }
        }
    });

    tel::Info("app: running — Ctrl+C to stop");

    /* Poll shutdown flag; real async main would use co_await here */
    while (!g_shutdown_requested) {
        using namespace std::chrono_literals;
        std::this_thread::sleep_for(100ms); // NOLINT(cppcoreguidelines-avoid-magic-numbers)
    }

    /* Graceful shutdown — order matters: stop Brain first (no more publishes),
       then Channel (flushes receive thread and bus) */
    tel::Info("app: shutdown initiated");
    brain->stop();

    /* Wait for channel to stop synchronously — stop() joins receive_thread_ */
    channel->stop().wait();

    tel::Info("app: shutdown complete");
    tel::Logger::Shutdown();
    return 0;
}

} // namespace aw::smlq_sfw::app
