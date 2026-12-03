#include "app/app.hpp"

#include "telemetry/logger.hpp"

#include <array>
#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include <aw/tobus/tobus.hpp>
#include <aw/tobus/transports/in_process_bus.hpp>
#include <aw/tpl/threading/tasks/task.hpp>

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

} // namespace

TEST_CASE("app: unwritable tdlib dir fails start-up with a non-zero code and a Critical record", "[app][run]") {
    ScratchCwd cwd;
    /* A path below a regular file can never become a directory. */
    std::ofstream(cwd.dir / "blocker") << "x";
    std::ofstream(cwd.dir / "config.json") << R"({"telemetry_enabled": false, "telegram": {"tdlib_db_path": ")"
                                           << (cwd.dir / "blocker" / "db").string() << R"("}})";

    REQUIRE(run_app((cwd.dir / "config.json").string()) == 3);

    const auto log = slurp(cwd.dir / "smlq_sfw.log");
    REQUIRE(log.contains("[critical]"));
    REQUIRE(log.contains("channel start failed"));
}

TEST_CASE("app: an exception escaping start-up is caught, logged and mapped to a non-zero code", "[app][run]") {
    ScratchCwd cwd;
    /* Logger::Init throws when the log file path is a directory. */
    fs::create_directory(cwd.dir / "smlq_sfw.log");
    std::ofstream(cwd.dir / "config.json") << "{}";

    REQUIRE(run_app((cwd.dir / "config.json").string()) == 3);
}

TEST_CASE("app: a config error returns its own exit code", "[app][run]") {
    ScratchCwd cwd;
    std::ofstream(cwd.dir / "config.json") << R"({"log_level": "LOUD"})";
    REQUIRE(run_app((cwd.dir / "config.json").string()) == 1);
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
