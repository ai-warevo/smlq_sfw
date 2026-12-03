#ifndef APP_ENV_HPP
#define APP_ENV_HPP

#include "telemetry/logger.hpp"

#include <string>

namespace aw::smlq_sfw::app {

/* Returns the env var value, or `fallback` when unset. */
std::string get_env_or(const char* key, const char* fallback);

/* Returns the env var parsed as int, or `fallback` when unset or not a valid integer. */
int get_env_int_or(const char* key, int fallback);

/* Returns the env var parsed as a finite double, or `fallback` when unset or invalid. */
double get_env_double_or(const char* key, double fallback);

/* Maps LOG_LEVEL text (TRACE/DEBUG/INFO/WARN/ERROR/CRITICAL) to a level; unknown text means Info. */
telemetry::LogLevel parse_log_level(const std::string& text);

} // namespace aw::smlq_sfw::app

#endif // APP_ENV_HPP
