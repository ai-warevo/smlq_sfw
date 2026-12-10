/** @file proactive.cpp The proactive section: its field map, key table, integral ranges and the rules
    validate_config() reports for the two bounds */

#include "core/config/proactive.hpp"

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

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(ProactiveConfig, enabled, cooldown_hours, daily_budget,
                                                ignore_quiet_hours)

namespace {

constexpr auto kProactiveKeys =
    std::to_array<std::string_view>({"enabled", "cooldown_hours", "daily_budget", "ignore_quiet_hours"});

constexpr auto kProactiveIntegers = std::to_array<config_detail::IntegralField>({
    {"/cooldown_hours", std::numeric_limits<int>::min(), std::numeric_limits<int>::max()},
    {"/daily_budget", std::numeric_limits<int>::min(), std::numeric_limits<int>::max()},
});

} // namespace

namespace config_detail {

std::expected<ProactiveConfig, std::string> parse_proactive(const nlohmann::json& doc) {
    const auto section = doc.find("proactive");
    if (section == doc.end()) return ProactiveConfig{};
    if (section->is_object()) {
        if (auto unknown = first_unknown_key(*section, "proactive.", kProactiveKeys); !unknown.empty()) {
            return std::unexpected(fmt::format("unknown key '{}'", unknown));
        }
        if (auto bad = first_bad_integer(*section, "proactive.", kProactiveIntegers); !bad.empty()) {
            return std::unexpected(std::move(bad));
        }
    }
    return decode<ProactiveConfig>(*section);
}

std::string validate_proactive(const ProactiveConfig& cfg) {
    /* 0 is legal on both — no cooldown, and never write — so only a negative one, which no policy can read, is a
       typo. The switch itself needs no rule: a boolean has no out-of-range value. */
    if (cfg.cooldown_hours < 0) return "proactive.cooldown_hours must be >= 0";
    if (cfg.daily_budget < 0) return "proactive.daily_budget must be >= 0";
    return {};
}

} // namespace config_detail

} // namespace aw::smlq_sfw::core
