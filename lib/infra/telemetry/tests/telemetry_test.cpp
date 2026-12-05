#include "telemetry/logger.hpp"

#include <catch2/catch_test_macros.hpp>
#include <spdlog/spdlog.h>

#include <filesystem>

namespace aw::smlq_sfw::telemetry {

TEST_CASE("telemetry: logger initializes and logs", "[telemetry]") {
    Logger::Init("test");

    // Template-struct syntax: instantiates struct, runs in constructor
    Info("test message {}", 42);
    Debug("debug {}", "hello");

    Logger::Shutdown();
    SUCCEED();
}

TEST_CASE("telemetry: ShouldLog respects level", "[telemetry]") {
    Logger::Init("test");
    Logger::SetLevel(LogLevel::Warn);

    REQUIRE_FALSE(Logger::ShouldLog(LogLevel::Debug));
    REQUIRE(Logger::ShouldLog(LogLevel::Error));

    Logger::Shutdown();
}

TEST_CASE("telemetry: every level logs and maps through ShouldLog", "[telemetry]") {
    Logger::Init("test");
    Logger::SetLevel(LogLevel::Trace);

    Trace("t {}", 1);
    Debug("d {}", 2);
    Info("i {}", 3);
    Warn("w {}", 4);
    Error("e {}", 5);
    Critical("c {}", 6);

    for (auto lvl :
         {LogLevel::Trace, LogLevel::Debug, LogLevel::Info, LogLevel::Warn, LogLevel::Error, LogLevel::Critical}) {
        REQUIRE(Logger::ShouldLog(lvl));
    }
    Logger::Shutdown();
}

TEST_CASE("telemetry: SetLevel filters lower levels for each threshold", "[telemetry]") {
    Logger::Init("test");

    Logger::SetLevel(LogLevel::Critical);
    REQUIRE_FALSE(Logger::ShouldLog(LogLevel::Error));
    REQUIRE(Logger::ShouldLog(LogLevel::Critical));

    Logger::SetLevel(LogLevel::Error);
    REQUIRE_FALSE(Logger::ShouldLog(LogLevel::Warn));
    REQUIRE(Logger::ShouldLog(LogLevel::Error));

    Logger::SetLevel(LogLevel::Info);
    REQUIRE_FALSE(Logger::ShouldLog(LogLevel::Debug));
    REQUIRE(Logger::ShouldLog(LogLevel::Info));

    Logger::SetLevel(LogLevel::Debug);
    REQUIRE_FALSE(Logger::ShouldLog(LogLevel::Trace));
    REQUIRE(Logger::ShouldLog(LogLevel::Debug));

    Logger::Shutdown();
}

TEST_CASE("telemetry: filtered-out messages skip formatting", "[telemetry]") {
    Logger::Init("test");
    Logger::SetLevel(LogLevel::Critical);
    Trace("dropped {}", 1);
    Debug("dropped {}", 2);
    Info("dropped {}", 3);
    Warn("dropped {}", 4);
    Error("dropped {}", 5);
    Logger::Shutdown();
    SUCCEED();
}

} // namespace aw::smlq_sfw::telemetry

namespace aw::smlq_sfw::telemetry {

TEST_CASE("telemetry: logging after Shutdown is dropped, never a crash", "[telemetry][shutdown]") {
    Logger::Init("test");
    Logger::Shutdown();

    REQUIRE_FALSE(Logger::ShouldLog(LogLevel::Critical));
    Trace("t {}", 1);
    Debug("d {}", 2);
    Info("i {}", 3);
    Warn("w {}", 4);
    Error("e {}", 5);
    Critical("c {}", 6);
    Logger::SetLevel(LogLevel::Debug);
    Logger::Shutdown(); /* idempotent */

    /* A fresh Init revives logging for the rest of the process. */
    Logger::Init("test");
    REQUIRE(Logger::ShouldLog(LogLevel::Critical));
    Logger::Shutdown();
}

/* A read-only rootfs (compose.prod.yml) or an unwritable working directory fails the file sink. Init must then
   still install a console-only logger: the container's first failure used to be the log file, before any line
   that could have explained it. The working directory is switched to a temp one where `smlq_sfw.log` is a
   directory, which can never be opened for writing on any platform. */
TEST_CASE("telemetry: an unopenable log file leaves a console-only logger instead of throwing", "[telemetry]") {
    const auto back = std::filesystem::current_path();
    const auto dir = std::filesystem::temp_directory_path() / "smlq_sfw_logger_test";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir / "smlq_sfw.log");
    std::filesystem::current_path(dir);

    Logger::Init("test");
    const auto sinks = spdlog::default_logger()->sinks().size();
    REQUIRE(Logger::ShouldLog(LogLevel::Warn));
    Logger::Shutdown();

    std::filesystem::current_path(back);
    std::filesystem::remove_all(dir);
    REQUIRE(sinks == 1);
}

} // namespace aw::smlq_sfw::telemetry
