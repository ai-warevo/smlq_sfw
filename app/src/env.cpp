#include "app/env.hpp"

#include <cmath>
#include <cstdlib>
#include <string>
#include <string_view>

namespace aw::smlq_sfw::app {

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

double get_env_double_or(const char* key, double fallback) {
    const char* val = std::getenv(key); // NOLINT(concurrency-mt-unsafe)
    if (val == nullptr) return fallback;
    try {
        std::size_t used = 0;
        const double parsed = std::stod(val, &used);
        return (used == std::string_view(val).size() && std::isfinite(parsed)) ? parsed : fallback;
    } catch (...) {
        return fallback;
    }
}

telemetry::LogLevel parse_log_level(const std::string& text) {
    using telemetry::LogLevel;
    if (text == "TRACE") return LogLevel::Trace;
    if (text == "DEBUG") return LogLevel::Debug;
    if (text == "WARN") return LogLevel::Warn;
    if (text == "ERROR") return LogLevel::Error;
    if (text == "CRITICAL") return LogLevel::Critical;
    return LogLevel::Info;
}

} // namespace aw::smlq_sfw::app
