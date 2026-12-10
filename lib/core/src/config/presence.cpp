/** @file presence.cpp The presence section: its field map, key table, integral range and the rule validate_config()
    reports for it */

#include "core/config/presence.hpp"

#include "config/json_support.hpp"
#include "config/sections.hpp"

#include <fmt/core.h>
#include <nlohmann/json.hpp>

#include <array>
#include <expected>
#include <limits>
#include <string>
#include <string_view>

namespace aw::smlq_sfw::core {

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(PresenceConfig, chatting_window_min, defer_replies,
                                                deferred_max_age_hours)

namespace {

constexpr auto kPresenceKeys =
    std::to_array<std::string_view>({"chatting_window_min", "defer_replies", "deferred_max_age_hours"});

constexpr auto kPresenceIntegers = std::to_array<config_detail::IntegralField>({
    {"/chatting_window_min", std::numeric_limits<int>::min(), std::numeric_limits<int>::max()},
    {"/deferred_max_age_hours", std::numeric_limits<int>::min(), std::numeric_limits<int>::max()},
});

} // namespace

namespace config_detail {

std::expected<PresenceConfig, std::string> parse_presence(const nlohmann::json& doc) {
    const auto section = doc.find("presence");
    if (section == doc.end()) return PresenceConfig{};
    if (section->is_object()) {
        if (auto unknown = first_unknown_key(*section, "presence.", kPresenceKeys); !unknown.empty()) {
            return std::unexpected(fmt::format("unknown key '{}'", unknown));
        }
        if (auto bad = first_bad_integer(*section, "presence.", kPresenceIntegers); !bad.empty()) {
            return std::unexpected(std::move(bad));
        }
    }
    return decode<PresenceConfig>(*section);
}

std::string validate_presence(const PresenceConfig& cfg) {
    /* 0 is legal — the chat is never `chatting`, and every queued turn expires at once — so only a negative, which no
       reader can make sense of, is a typo. */
    if (cfg.chatting_window_min < 0) return "presence.chatting_window_min must be >= 0";
    if (cfg.deferred_max_age_hours < 0) return "presence.deferred_max_age_hours must be >= 0";
    return {};
}

} // namespace config_detail

} // namespace aw::smlq_sfw::core
