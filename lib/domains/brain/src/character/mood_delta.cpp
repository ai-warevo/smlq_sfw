/** @file mood_delta.cpp parse_mood_delta: the proposal's JSON answer as a MoodSignal, or the one reason it is not one */

#include "brain/mood.hpp"

#include <nlohmann/json.hpp>

#include <cmath>
#include <string>
#include <string_view>

namespace aw::smlq_sfw::brain {

namespace {

using nlohmann::json;

/* One field, or the reason it is not one: a number, finite, inside the schema's own bound. */
std::expected<double, std::string_view> delta(const json& answer, const char* key) {
    const auto& field = answer.at(key);
    if (!field.is_number()) return std::unexpected(std::string_view{"a delta is not a number"});
    /* JSON has no NaN, but a value past the double range arrives as infinity, and a comparison against it is false
       rather than true, so the order of these two checks is the whole check. */
    const auto value = field.get<double>();
    if (!std::isfinite(value) || value < -kMoodDeltaLimit || value > kMoodDeltaLimit) {
        return std::unexpected(std::string_view{"a delta is outside -1..1"});
    }
    return value;
}

} // namespace

std::expected<MoodSignal, std::string_view> parse_mood_delta(std::string_view answer) {
    const auto doc = json::parse(answer, nullptr, false);
    if (doc.is_discarded() || !doc.is_object() || doc.size() != 3 || !doc.contains("valence_delta") ||
        !doc.contains("arousal_delta") || !doc.contains("energy_delta")) {
        return std::unexpected(std::string_view{"the answer is not an object holding only the three deltas"});
    }
    const auto valence = delta(doc, "valence_delta");
    if (!valence) return std::unexpected(valence.error());
    const auto arousal = delta(doc, "arousal_delta");
    if (!arousal) return std::unexpected(arousal.error());
    const auto energy = delta(doc, "energy_delta");
    if (!energy) return std::unexpected(energy.error());
    return MoodSignal{.valence = *valence, .arousal = *arousal, .energy = *energy};
}

} // namespace aw::smlq_sfw::brain
