#include "app/env.hpp"

#include "test_env.hpp"

#include <catch2/catch_test_macros.hpp>

namespace app = aw::smlq_sfw::app;
using aw::smlq_sfw::telemetry::LogLevel;

namespace {
constexpr const char* kKey = "SMLQ_TEST_ENV_KEY";
} // namespace

TEST_CASE("app: get_env_or", "[app][env]") {
    smlq_test::unset_env(kKey);
    REQUIRE(app::get_env_or(kKey, "fb") == "fb");
    smlq_test::set_env(kKey, "value");
    REQUIRE(app::get_env_or(kKey, "fb") == "value");
    smlq_test::unset_env(kKey);
}

TEST_CASE("app: parse_log_level", "[app][env]") {
    REQUIRE(app::parse_log_level("TRACE") == LogLevel::Trace);
    REQUIRE(app::parse_log_level("DEBUG") == LogLevel::Debug);
    REQUIRE(app::parse_log_level("INFO") == LogLevel::Info);
    REQUIRE(app::parse_log_level("WARN") == LogLevel::Warn);
    REQUIRE(app::parse_log_level("ERROR") == LogLevel::Error);
    REQUIRE(app::parse_log_level("CRITICAL") == LogLevel::Critical);
    REQUIRE(app::parse_log_level("bogus") == LogLevel::Info);
    REQUIRE(app::parse_log_level("") == LogLevel::Info);
}
