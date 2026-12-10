/** @file quiet_hours.cpp The quiet_hours section: its `HH:MM` window decoded into minutes after local midnight, its
    key table and the rule validate_config() reports for it */

/* The section holds two strings and the struct holds two numbers, so there is no nlohmann macro: the decoder would
   take "22:00" at face value and a typo would reach the policy as a window nobody meant. The parse is the check. */

#include "core/config/quiet_hours.hpp"

#include "config/json_support.hpp"
#include "config/sections.hpp"

#include <fmt/core.h>
#include <nlohmann/json.hpp>

#include <array>
#include <charconv>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace aw::smlq_sfw::core {

namespace {

constexpr auto kQuietHoursKeys = std::to_array<std::string_view>({"start", "end"});

/* Exactly two digits, a colon, two digits, and a real time of day: one spelling, because a file that says "8:00" and
   one that says "08:00" would otherwise be two windows a reader has to compare by hand. Each half is parsed whole —
   from_chars must consume both characters — so "8:0", " 8:" and "1x" are refused rather than half-read, and an
   unsigned parse refuses the sign that would make "-1" a number. */
std::optional<std::uint16_t> parse_hhmm(std::string_view text) {
    if (text.size() != 5 || text.substr(2, 1) != ":") return std::nullopt;
    unsigned hours = 0;
    unsigned minutes = 0;
    const char* const begin = text.data();
    const auto parsed_hours = std::from_chars(begin, begin + 2, hours);
    const auto parsed_minutes = std::from_chars(begin + 3, begin + 5, minutes);
    const bool whole = parsed_hours.ec == std::errc{} && parsed_hours.ptr == begin + 2 &&
                       parsed_minutes.ec == std::errc{} && parsed_minutes.ptr == begin + 5;
    if (!whole || hours > 23 || minutes > 59) return std::nullopt;
    return static_cast<std::uint16_t>((hours * 60) + minutes);
}

/* One end of the window: absent keeps the default, anything but an `HH:MM` string is refused by key — never echoed,
   like every other validation message. */
std::expected<std::uint16_t, std::string> read_window(const nlohmann::json& section, std::string_view key,
                                                      std::uint16_t fallback) {
    const auto entry = section.find(key);
    if (entry == section.end()) return fallback;
    if (!entry->is_string()) {
        return std::unexpected(fmt::format("wrong field type: quiet_hours.{} must be an HH:MM string", key));
    }
    const auto minute = parse_hhmm(entry->get<std::string>());
    if (!minute) return std::unexpected(fmt::format("quiet_hours.{} must be HH:MM between 00:00 and 23:59", key));
    return *minute;
}

} // namespace

namespace config_detail {

std::expected<QuietHoursConfig, std::string> parse_quiet_hours(const nlohmann::json& doc) {
    const auto section = doc.find("quiet_hours");
    if (section == doc.end()) return QuietHoursConfig{};
    if (!section->is_object()) return std::unexpected("wrong field type: quiet_hours must be an object");
    if (auto unknown = first_unknown_key(*section, "quiet_hours.", kQuietHoursKeys); !unknown.empty()) {
        return std::unexpected(fmt::format("unknown key '{}'", unknown));
    }
    QuietHoursConfig cfg;
    auto start = read_window(*section, "start", cfg.start_minute);
    if (!start) return std::unexpected(std::move(start.error()));
    auto end = read_window(*section, "end", cfg.end_minute);
    if (!end) return std::unexpected(std::move(end.error()));
    cfg.start_minute = *start;
    cfg.end_minute = *end;
    return cfg;
}

std::string validate_quiet_hours(const QuietHoursConfig& cfg) {
    /* A window with no length is not "no window": the operator who wants the night unguarded says so with
       `proactive.ignore_quiet_hours`, and this one is caught at start rather than silently disabling the check. */
    if (cfg.start_minute == cfg.end_minute) return "quiet_hours.start and quiet_hours.end must differ";
    return {};
}

} // namespace config_detail

} // namespace aw::smlq_sfw::core
