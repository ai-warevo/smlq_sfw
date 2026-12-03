#include "app/env.hpp"

#include <cstdlib>
#include <string>

namespace aw::smlq_sfw::app {

std::string get_env_or(const char* key, const char* fallback) {
    const char* val = std::getenv(key); // NOLINT(concurrency-mt-unsafe)
    return (val != nullptr) ? val : fallback;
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
