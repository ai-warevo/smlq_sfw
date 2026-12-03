#ifndef APP_ENV_HPP
#define APP_ENV_HPP

#include "telemetry/logger.hpp"

#include <string>

namespace aw::smlq_sfw::app {

/* Returns the env var value, or `fallback` when unset. */
std::string get_env_or(const char* key, const char* fallback);

/* Maps log_level text (TRACE/DEBUG/INFO/WARN/ERROR/CRITICAL) to a level; unknown text means Info. */
telemetry::LogLevel parse_log_level(const std::string& text);

} // namespace aw::smlq_sfw::app

#endif // APP_ENV_HPP
