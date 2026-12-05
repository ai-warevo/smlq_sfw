#include "app/app.hpp"
#include "app/runtime.hpp"

#include "core/events/channel.hpp"
#include "core/events/messaging.hpp"
#include "telemetry/logger.hpp"

#include <array>
#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <future>
#include <iterator>
#include <memory>
#include <mutex>
#include <nlohmann/json.hpp>
#include <span>
#include <string>
#include <stdexcept>
#include <thread>
#include <vector>

#include <aw/tobus/tobus.hpp>
#include <aw/tobus/transports/in_process_bus.hpp>
#include <aw/tpl/threading/tasks/task.hpp>

#include <csignal>

/*
 * app::run loops until a signal or a fatal condition; the tests below drive the fatal paths, which end by themselves.
 * Each run works in a scratch directory because Logger::Init writes smlq_sfw.log into the cwd.
 */

namespace {

namespace fs = std::filesystem;

struct ScratchCwd {
    fs::path old = fs::current_path();
    fs::path dir = fs::temp_directory_path() / "smlq_app_run_test";
    ScratchCwd() {
        fs::remove_all(dir);
        fs::create_directories(dir);
        fs::current_path(dir);
    }
    ~ScratchCwd() {
        /* run() shuts the logger down; later tests in this process still log. */
        fs::current_path(old);
        aw::smlq_sfw::telemetry::Logger::Init("test");
        fs::remove_all(dir);
    }
    ScratchCwd(const ScratchCwd&) = delete;
    ScratchCwd& operator=(const ScratchCwd&) = delete;
};

int run_app(const std::string& config_path) {
    std::vector<std::string> storage{"smlq_sfw", "--config", config_path};
    std::vector<char*> argv{storage.at(0).data(), storage.at(1).data(), storage.at(2).data()};
    return aw::smlq_sfw::app::run(static_cast<int>(argv.size()), std::span<char*>{argv});
}

std::string slurp(const fs::path& path) {
    std::ifstream in(path);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

struct ManualStop final : aw::smlq_sfw::app::StopSource {
    std::atomic<bool> requested{false};
    std::atomic<bool> brain_stop_observed{false};
    [[nodiscard]] bool stop_requested() const noexcept override { return requested.load(); }
    void request_stop() noexcept override { requested.store(true); }
    void brain_stopped() noexcept override { brain_stop_observed.store(true); }
};

/* Lifecycle-only like the real IChannel: it receives outbound traffic as bus commands, subscribed in start() and
   cancelled in stop(), which is also how the production graph reaches a channel. */
struct FakeChannel final : aw::smlq_sfw::core::channel::IChannel {
    FakeChannel(std::shared_ptr<aw::tobus::IEventBus> event_bus, std::atomic<bool>& started_value,
                std::atomic<bool>& stopped_value, std::atomic<int>& sends_value, std::atomic<int>& typings_value,
                std::mutex& mutex_value, std::vector<std::string>& order_value, bool throw_value = false)
        : bus(std::move(event_bus)),
          started(started_value),
          stopped(stopped_value),
          sends(sends_value),
          typings(typings_value),
          mutex(mutex_value),
          order(order_value),
          throw_on_start(throw_value) {}

    FakeChannel(std::shared_ptr<aw::tobus::IEventBus> event_bus, ManualStop& stop_value,
                std::atomic<bool>& started_value, std::atomic<bool>& stopped_value, std::atomic<int>& sends_value,
                std::atomic<int>& typings_value, std::mutex& mutex_value, std::vector<std::string>& order_value,
                bool throw_value = false)
        : bus(std::move(event_bus)),
          stop_source(&stop_value),
          started(started_value),
          stopped(stopped_value),
          sends(sends_value),
          typings(typings_value),
          mutex(mutex_value),
          order(order_value),
          throw_on_start(throw_value) {}

    std::shared_ptr<aw::tobus::IEventBus> bus;
    ManualStop* stop_source = nullptr;
    std::atomic<bool>& started;
    std::atomic<bool>& stopped;
    std::atomic<int>& sends;
    std::atomic<int>& typings;
    std::mutex& mutex;
    std::vector<std::string>& order;
    bool throw_on_start = false;
    std::vector<aw::tobus::Subscription> subscriptions;

    aw::tpl::threading::tasks::Task<void> start() override {
        if (throw_on_start) throw std::runtime_error("fake start");
        subscriptions.push_back(bus->subscribe<aw::smlq_sfw::core::channel::SendMessageCommand>(
            // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines)
            [this](aw::smlq_sfw::core::channel::SendMessageCommand) -> aw::tpl::threading::tasks::Task<void> {
                sends.fetch_add(1);
                co_return;
            }));
        subscriptions.push_back(bus->subscribe<aw::smlq_sfw::core::channel::SendTypingCommand>(
            // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines)
            [this](aw::smlq_sfw::core::channel::SendTypingCommand) -> aw::tpl::threading::tasks::Task<void> {
                typings.fetch_add(1);
                co_return;
            }));
        started.store(true);
        co_return;
    }
    aw::tpl::threading::tasks::Task<void> stop() override {
        {
            std::scoped_lock lock(mutex);
            order.emplace_back(stop_source != nullptr && !stop_source->brain_stop_observed.load() ? "invalid"
                                                                                                  : "channel stopped");
        }
        subscriptions.clear();
        stopped.store(true);
        co_return;
    }
    /* The first step of the shutdown order: recorded before Brain's stop() can have been observed. */
    void stop_accepting() override {
        std::scoped_lock lock(mutex);
        order.emplace_back(stop_source != nullptr && stop_source->brain_stop_observed.load() ? "invalid"
                                                                                             : "accepting stopped");
    }
};

} // namespace

TEST_CASE("app: unwritable tdlib dir fails start-up with a non-zero code and a Critical record", "[app][run]") {
    ScratchCwd cwd;
    /* A path below a regular file can never become a directory. Valid credentials keep exit 3 (not the config exit 1). */
    std::ofstream(cwd.dir / "blocker") << "x";
    /* Built with nlohmann, not by string concatenation: a Windows temp path contains backslashes, which an
       unescaped JSON literal turns into invalid escapes and the loader then rejects with exit 1. */
    const nlohmann::json config{
        {"telemetry_enabled", false},
        {"telegram",
         {{"tdlib_db_path", (cwd.dir / "blocker" / "db").string()},
          {"api_id", 1},
          {"api_hash", "abcdef0123456789abcdef0123456789"},
          {"husband_user_id", 1}}},
    };
    std::ofstream(cwd.dir / "config.json") << config.dump();

    REQUIRE(run_app((cwd.dir / "config.json").string()) == 3);

    const auto log = slurp(cwd.dir / "smlq_sfw.log");
    REQUIRE(log.contains("[critical]"));
    REQUIRE(log.contains("channel start failed"));
}

/* The container's read-only rootfs (compose.prod.yml) makes smlq_sfw.log unopenable: the logger keeps its console
   sink and start-up goes on far enough to report the real problem — here the config error with its own exit code. */
TEST_CASE("app: an unopenable log file does not fail start-up", "[app][run]") {
    ScratchCwd cwd;
    fs::create_directory(cwd.dir / "smlq_sfw.log");
    std::ofstream(cwd.dir / "config.json") << "{}";

    REQUIRE(run_app((cwd.dir / "config.json").string()) == 1);
}

TEST_CASE("app: an exception escaping start-up is caught, logged and mapped to a non-zero code", "[app][run]") {
    ScratchCwd cwd;
    /* The factory stands in for any collaborator that throws while the graph is built. */
    aw::smlq_sfw::core::Config config;
    config.telemetry_enabled = false;
    aw::smlq_sfw::telemetry::Logger::Init("exception-test");
    const aw::smlq_sfw::app::ChannelFactory factory =
        [](std::shared_ptr<aw::tobus::IEventBus>, const aw::smlq_sfw::core::TelegramConfig&,
           std::shared_ptr<aw::smlq_sfw::core::ITelemetry>) -> std::unique_ptr<aw::smlq_sfw::core::channel::IChannel> {
        throw std::runtime_error("factory exploded");
    };
    REQUIRE(aw::smlq_sfw::app::run_with_signals(config, factory) == 3);
    aw::smlq_sfw::telemetry::Logger::Shutdown();

    const auto log = slurp(cwd.dir / "smlq_sfw.log");
    REQUIRE(log.contains("[critical]"));
    REQUIRE(log.contains("factory exploded"));
}

TEST_CASE("app: a config error returns its own exit code", "[app][run]") {
    ScratchCwd cwd;
    /* Placeholders from config.json.example: fail closed before any domain object exists. */
    std::ofstream(cwd.dir / "config.json") << R"({"telegram": {"api_id": 0, "api_hash": "YOUR_API_HASH"}})";
    REQUIRE(run_app((cwd.dir / "config.json").string()) == 1);

    const auto log = slurp(cwd.dir / "smlq_sfw.log");
    REQUIRE(log.contains("[critical]"));
    REQUIRE(log.contains("telegram.api_id must be > 0"));
    REQUIRE_FALSE(log.contains("YOUR_API_HASH"));
}

TEST_CASE("app: configured graph dispatches commands and stops brain between the channel's two shutdown steps",
          "[app][run]") {
    ScratchCwd cwd;
    aw::smlq_sfw::core::Config config;
    config.telemetry_enabled = false;
    ManualStop stop;
    std::atomic<bool> started{false};
    std::atomic<bool> stopped{false};
    std::atomic<int> sends{0};
    std::atomic<int> typings{0};
    std::mutex mutex;
    std::vector<std::string> order;
    std::shared_ptr<aw::tobus::IEventBus> captured_bus;
    std::atomic<int> result{0};

    std::thread worker([&] {
        const aw::smlq_sfw::app::ChannelFactory factory = [&](std::shared_ptr<aw::tobus::IEventBus> bus,
                                                              const aw::smlq_sfw::core::TelegramConfig&,
                                                              std::shared_ptr<aw::smlq_sfw::core::ITelemetry>) {
            captured_bus = bus;
            auto channel = std::make_unique<FakeChannel>(bus, stop, started, stopped, sends, typings, mutex, order);
            return std::unique_ptr<aw::smlq_sfw::core::channel::IChannel>(std::move(channel));
        };
        result.store(aw::smlq_sfw::app::run_configured(config, factory, stop));
    });

    while (!started.load())
        std::this_thread::yield();
    aw::smlq_sfw::core::channel::SendMessageCommand message;
    message.trace_id = "trace-message";
    message.message.chat_id = 42;
    message.message.text = "hello";
    captured_bus->publish(message);
    aw::smlq_sfw::core::channel::SendTypingCommand typing;
    typing.trace_id = "trace-typing";
    typing.chat_id = 42;
    captured_bus->publish(typing);
    captured_bus->drain().wait();
    REQUIRE(sends.load() == 1);
    REQUIRE(typings.load() == 1);
    stop.request_stop();
    worker.join();
    REQUIRE(stopped.load());
    /* stop_accepting() before brain_stopped(), stop() after it: neither call may land on the wrong side of Brain. */
    {
        std::scoped_lock lock(mutex);
        REQUIRE(order == std::vector<std::string>{"accepting stopped", "channel stopped"});
    }
}

TEST_CASE("app: configured graph maps channel start failure", "[app][run]") {
    aw::smlq_sfw::core::Config config;
    config.telemetry_enabled = false;
    ManualStop stop;
    std::atomic<bool> started{false};
    std::atomic<bool> stopped{false};
    std::atomic<int> sends{0};
    std::atomic<int> typings{0};
    std::mutex mutex;
    std::vector<std::string> order;
    std::atomic<int> result{0};
    std::thread worker([&] {
        const aw::smlq_sfw::app::ChannelFactory factory = [&](std::shared_ptr<aw::tobus::IEventBus> bus,
                                                              const aw::smlq_sfw::core::TelegramConfig&,
                                                              std::shared_ptr<aw::smlq_sfw::core::ITelemetry>) {
            auto channel =
                std::make_unique<FakeChannel>(bus, stop, started, stopped, sends, typings, mutex, order, true);
            return std::unique_ptr<aw::smlq_sfw::core::channel::IChannel>(std::move(channel));
        };
        result.store(aw::smlq_sfw::app::run_configured(config, factory, stop));
    });
    worker.join();
    REQUIRE(result.load() == 3);
    REQUIRE(stopped.load());
}
TEST_CASE("app: SIGTERM stops configured application within bounded time", "[app][signal]") {
    ScratchCwd cwd;
    aw::smlq_sfw::core::Config config;
    config.telemetry_enabled = false;
    std::atomic<bool> started{false};
    std::atomic<bool> stopped{false};
    std::atomic<int> sends{0};
    std::atomic<int> typings{0};
    std::mutex mutex;
    std::vector<std::string> order;
    ManualStop stop;
    std::promise<int> result_promise;
    auto result = result_promise.get_future();

    aw::smlq_sfw::telemetry::Logger::Init("signal-test");
    std::thread worker([&] {
        const aw::smlq_sfw::app::ChannelFactory factory = [&](std::shared_ptr<aw::tobus::IEventBus> bus,
                                                              const aw::smlq_sfw::core::TelegramConfig&,
                                                              std::shared_ptr<aw::smlq_sfw::core::ITelemetry>) {
            auto channel = std::make_unique<FakeChannel>(bus, stop, started, stopped, sends, typings, mutex, order);
            return std::unique_ptr<aw::smlq_sfw::core::channel::IChannel>(std::move(channel));
        };
        result_promise.set_value(aw::smlq_sfw::app::run_with_signals(config, factory));
    });

    REQUIRE(result.wait_for(std::chrono::seconds(1)) == std::future_status::timeout);
    REQUIRE(started.load());
    REQUIRE(std::raise(SIGTERM) == 0);
    REQUIRE(result.wait_for(std::chrono::seconds(5)) == std::future_status::ready);
    REQUIRE(result.get() == 0);
    worker.join();
    REQUIRE(stopped.load());
    aw::smlq_sfw::telemetry::Logger::Shutdown();
}

TEST_CASE("InProcessBus publish, subscribe, and drain work", "[tobus]") {
    struct TestEvent {
        int value = 0;
    };

    aw::tobus::InProcessBus bus;
    auto received = std::make_shared<std::atomic<int>>(0);

    auto sub = bus.subscribe<TestEvent>(
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines)
        [received_ptr = received](TestEvent event) -> aw::tpl::threading::tasks::Task<void> {
            received_ptr->store(event.value, std::memory_order_release);
            co_return;
        });

    bus.publish(TestEvent{42});
    bus.drain().wait();

    REQUIRE(received->load(std::memory_order_acquire) == 42);
}