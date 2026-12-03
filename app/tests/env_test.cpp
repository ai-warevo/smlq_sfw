#include "app/env.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cstdlib>

namespace app = aw::smlq_sfw::app;
using aw::smlq_sfw::telemetry::LogLevel;

namespace {
constexpr const char* kKey = "SMLQ_TEST_ENV_KEY";
} // namespace

TEST_CASE("app: get_env_or", "[app][env]") {
    ::unsetenv(kKey);
    REQUIRE(app::get_env_or(kKey, "fb") == "fb");
    ::setenv(kKey, "value", 1);
    REQUIRE(app::get_env_or(kKey, "fb") == "value");
    ::unsetenv(kKey);
}

TEST_CASE("app: get_env_int_or", "[app][env]") {
    ::unsetenv(kKey);
    REQUIRE(app::get_env_int_or(kKey, 7) == 7);
    ::setenv(kKey, "42", 1);
    REQUIRE(app::get_env_int_or(kKey, 7) == 42);
    ::setenv(kKey, "not-a-number", 1);
    REQUIRE(app::get_env_int_or(kKey, 7) == 7);
    ::setenv(kKey, "99999999999999999999", 1); /* out of range -> stoi throws */
    REQUIRE(app::get_env_int_or(kKey, 7) == 7);
    ::unsetenv(kKey);
}

TEST_CASE("app: get_env_double_or", "[app][env]") {
    ::unsetenv(kKey);
    REQUIRE(app::get_env_double_or(kKey, 1.5) == 1.5);
    ::setenv(kKey, "0.25", 1);
    REQUIRE(app::get_env_double_or(kKey, 1.5) == 0.25);
    ::setenv(kKey, "2x", 1); /* trailing garbage is rejected, not silently truncated */
    REQUIRE(app::get_env_double_or(kKey, 1.5) == 1.5);
    ::setenv(kKey, "nan", 1);
    REQUIRE(app::get_env_double_or(kKey, 1.5) == 1.5);
    ::setenv(kKey, "", 1);
    REQUIRE(app::get_env_double_or(kKey, 1.5) == 1.5);
    ::unsetenv(kKey);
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
