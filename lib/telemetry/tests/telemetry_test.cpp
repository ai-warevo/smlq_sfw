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

} // namespace aw::smlq_sfw::telemetry
