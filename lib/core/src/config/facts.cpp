/** @file facts.cpp The facts section: its field map, its key table and the parse validate_config() runs over it */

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

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(FactsConfig, enabled, extract_contacts)

namespace {

constexpr auto kFactsKeys = std::to_array<std::string_view>({"enabled", "extract_contacts"});

} // namespace

namespace config_detail {

/* Two booleans have no rule of their own: a wrong type is the decoder's error, and every pair of values is a valid
   configuration. So there is no validate_facts(), and validate_config() does not call one. */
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

} // namespace config_detail

} // namespace aw::smlq_sfw::core
