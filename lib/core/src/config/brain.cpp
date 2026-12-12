/** @file brain.cpp The brain section: its field map and key table. No rule is validated here — a boolean has no
    out-of-range value, and a wrong type is the decoder's own wrong-field-type error. */

#include "core/config/brain.hpp"

#include "config/json_support.hpp"
#include "config/sections.hpp"

#include <fmt/core.h>
#include <nlohmann/json.hpp>

#include <array>
#include <expected>
#include <string>
#include <string_view>

namespace aw::smlq_sfw::core {

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(BrainConfig, typos_enabled, live_reply)

namespace {

constexpr auto kBrainKeys = std::to_array<std::string_view>({"typos_enabled", "live_reply"});

} // namespace

namespace config_detail {

std::expected<BrainConfig, std::string> parse_brain(const nlohmann::json& doc) {
    const auto section = doc.find("brain");
    if (section == doc.end()) return BrainConfig{};
    if (section->is_object()) {
        if (auto unknown = first_unknown_key(*section, "brain.", kBrainKeys); !unknown.empty()) {
            return std::unexpected(fmt::format("unknown key '{}'", unknown));
        }
    }
    return decode<BrainConfig>(*section);
}

} // namespace config_detail

} // namespace aw::smlq_sfw::core
