/** @file logging.hpp LoggingConfig and the one spelling of the six level names */

#ifndef CORE_CONFIG_LOGGING_HPP
#define CORE_CONFIG_LOGGING_HPP

#include "core/types.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace aw::smlq_sfw::core {

/* Maps TRACE/DEBUG/INFO/WARN/ERROR/CRITICAL, in any letter case, to the level; nullopt for anything else. The one
   spelling of the table: validate_config() rejects an unrecognised config value by name instead of falling back
   silently, so the operator's `debug` is never quietly run as INFO. */
[[nodiscard]] std::optional<LogLevel> parse_log_level(std::string_view text);

/* The canonical upper-case name of a level, for records that state the level in effect. */
[[nodiscard]] std::string_view log_level_name(LogLevel level);

struct LoggingConfig {
    /* TRACE, DEBUG, INFO, WARN, ERROR or CRITICAL. */
    std::string level = "INFO";
    /* The file sink: appended to on every start, and at max_size_mb renamed to smlq_sfw.1.log, .2.log, …
       (max_files of them kept). Relative to the working directory; empty logs to stdout only. */
    std::string file = "smlq_sfw.log";
    int max_size_mb = 16;
    int max_files = 3;
};

} // namespace aw::smlq_sfw::core

#endif // CORE_CONFIG_LOGGING_HPP
