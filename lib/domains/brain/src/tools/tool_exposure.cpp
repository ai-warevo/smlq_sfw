/** @file tool_exposure.cpp The exposure cut: at most eight tools and 1,200 characters of the tools payload */

#include "tool_exposure.hpp"

#include "telemetry/logger.hpp"

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::brain {

namespace {

/* A character is a code point, as the reply's cap and the schema's maxLength count them: a Russian description is
   two bytes a character, and counting bytes would drop a tool the payload has room for. */
std::size_t code_points(std::string_view text) {
    return static_cast<std::size_t>(
        std::ranges::count_if(text, [](char byte) { return (static_cast<unsigned char>(byte) & 0xC0) != 0x80; }));
}

/* What one tool costs the payload, measured on the wire form
   `{"type":"function","function":{"name":…,"description":…,"parameters":…}}`: the frame's 70 characters, and every
   spec's own three values. The connecting commas and the array's brackets are the request's few, not a tool's. */
constexpr std::size_t kToolFrameChars = 70;

std::size_t tool_chars(const core::ToolSpec& spec) {
    return code_points(spec.name) + code_points(spec.description) + code_points(spec.parameters_json) + kToolFrameChars;
}

} // namespace

std::vector<core::ToolSpec> exposed_tools(const core::ToolCatalog& catalog, const core::TraceId& trace_id) {
    std::vector<core::ToolSpec> exposed;
    std::size_t chars = 0;
    for (const auto& spec : catalog.specs) {
        if (exposed.size() == kMaxExposedTools) break;
        const auto cost = tool_chars(spec);
        /* A single tool over the whole budget would be dropped too — it is not an exposure, and 122's retrieval is
           what will make a large tool usable. */
        if (chars + cost > kMaxExposedChars) break;
        chars += cost;
        exposed.push_back(spec);
    }
    if (exposed.size() < catalog.specs.size()) {
        /* Names and descriptions are the catalog's own words, not a message's; the counts are what an operator needs
           to see that the registry outgrew the reserve. */
        tel::Warn("brain: tool catalog over the exposure bound trace_id={} version={} exposed={} dropped={}", trace_id,
                  catalog.version, exposed.size(), catalog.specs.size() - exposed.size());
    }
    return exposed;
}

} // namespace aw::smlq_sfw::brain
