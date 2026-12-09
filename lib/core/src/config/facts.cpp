/** @file facts.cpp The facts section: its field map, its key table and the rule validate_config() reports for the
    prompt's confidence floor */

#include "core/config/facts.hpp"

#include "config/json_support.hpp"
#include "config/sections.hpp"

#include <fmt/core.h>
#include <nlohmann/json.hpp>

#include <array>
#include <expected>
#include <string>
#include <string_view>
#include <utility>

namespace aw::smlq_sfw::core {

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(FactsConfig, enabled, extract_contacts, min_confidence)

namespace {

constexpr auto kFactsKeys = std::to_array<std::string_view>({"enabled", "extract_contacts", "min_confidence"});

} // namespace

namespace config_detail {

std::expected<FactsConfig, std::string> parse_facts(const nlohmann::json& doc) {
    const auto section = doc.find("facts");
    if (section == doc.end()) return FactsConfig{};
    if (section->is_object()) {
        if (auto unknown = first_unknown_key(*section, "facts.", kFactsKeys); !unknown.empty()) {
            return std::unexpected(fmt::format("unknown key '{}'", unknown));
        }
    }
    return decode<FactsConfig>(*section);
}

std::string validate_facts(const FactsConfig& cfg) {
    /* A floor outside 0..1 would either recall nothing or recall everything, so it is a typo, not a policy. The store
       refuses the same range from its own side, but the operator's typo is caught at start, before a reply. */
    if (cfg.min_confidence < 0.0 || cfg.min_confidence > 1.0) return "facts.min_confidence must be in 0..1";
    return {};
}

} // namespace config_detail

} // namespace aw::smlq_sfw::core
