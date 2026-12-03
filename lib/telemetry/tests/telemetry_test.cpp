#include "telemetry/logger.hpp"

#include <catch2/catch_test_macros.hpp>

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

} // namespace aw::smlq_sfw::telemetry
