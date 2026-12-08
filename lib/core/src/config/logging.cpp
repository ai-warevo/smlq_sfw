/** @file logging.cpp The logging section: its field map, key table and integral ranges, the one table of level names,
    and the rules validate_config() reports for the sink. */

#include "core/config/logging.hpp"

#include "config/json_support.hpp"
#include "config/sections.hpp"

#include <fmt/core.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace aw::smlq_sfw::core {

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(LoggingConfig, level, file, max_size_mb, max_files)

namespace {

constexpr auto kLoggingKeys = std::to_array<std::string_view>({"level", "file", "max_size_mb", "max_files"});

constexpr auto kLoggingIntegers = std::to_array<config_detail::IntegralField>({
    {"/max_size_mb", std::numeric_limits<int>::min(), std::numeric_limits<int>::max()},
    {"/max_files", std::numeric_limits<int>::min(), std::numeric_limits<int>::max()},
});

/* The one table of level names, in LogLevel order: parse_log_level() and log_level_name() both read it. */
constexpr std::array<std::string_view, 6> kLogLevelNames{"TRACE", "DEBUG", "INFO", "WARN", "ERROR", "CRITICAL"};

/* `text` in any letter case against an upper-case name. */
bool iequals_upper(std::string_view text, std::string_view upper) {
    return text.size() == upper.size() && std::ranges::equal(text, upper, [](char x, char y) {
               return std::toupper(static_cast<unsigned char>(x)) == y;
           });
}

} // namespace

std::optional<LogLevel> parse_log_level(std::string_view text) {
    for (std::size_t i = 0; i < kLogLevelNames.size(); ++i) {
        if (iequals_upper(text, kLogLevelNames.at(i))) return static_cast<LogLevel>(i);
    }
    return std::nullopt;
}

std::string_view log_level_name(LogLevel level) {
    return kLogLevelNames.at(static_cast<std::size_t>(level));
}

namespace config_detail {

std::expected<LoggingConfig, std::string> parse_logging(const nlohmann::json& doc) {
    const auto section = doc.find("logging");
    if (section == doc.end()) return LoggingConfig{};
    if (section->is_object()) {
        if (auto unknown = first_unknown_key(*section, "logging.", kLoggingKeys); !unknown.empty()) {
            return std::unexpected(fmt::format("unknown key '{}'", unknown));
        }
        if (auto bad = first_bad_integer(*section, "logging.", kLoggingIntegers); !bad.empty()) {
            return std::unexpected(std::move(bad));
        }
    }
    return decode<LoggingConfig>(*section);
}

std::string validate_logging(const LoggingConfig& cfg) {
    if (!parse_log_level(cfg.level)) {
        return fmt::format("logging.level must be one of TRACE, DEBUG, INFO, WARN, ERROR, CRITICAL, got '{}'",
                           cfg.level);
    }
    /* Rejected here by name rather than by the sink: a zero size makes spdlog refuse the file (dropped with a Warn),
       a zero count makes it truncate the file at every rotation. */
    if (cfg.max_size_mb <= 0) return "logging.max_size_mb must be > 0";
    if (cfg.max_files <= 0) return "logging.max_files must be > 0";
    return {};
}

} // namespace config_detail

} // namespace aw::smlq_sfw::core
