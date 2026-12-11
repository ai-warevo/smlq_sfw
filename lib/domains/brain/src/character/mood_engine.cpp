/** @file mood_engine.cpp MoodEngine: one chat's mood over the store, the deterministic return toward the baseline, the
    clamped write and the one Warn a row this build cannot use produces */

#include "brain/mood.hpp"

#include "telemetry/logger.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace tel = aw::smlq_sfw::telemetry;
namespace tasks = aw::tpl::threading::tasks;

namespace aw::smlq_sfw::brain {

namespace {

/* The neutral baseline, named once: `MoodState`'s own defaults are it. */
constexpr MoodState kBaseline{};

constexpr std::string_view kFallbackNote = "the reply is coloured by the neutral baseline";

bool inside(double value, double low, double high) {
    return std::isfinite(value) && value >= low && value <= high;
}

/* A row this build can use: every component finite and inside its bound. The check lives here, not in the schema,
   because the bounds are Brain's and the engine is what falls back. */
bool usable(const core::MoodRecord& row) {
    return inside(row.valence, kMoodValenceMin, kMoodValenceMax) &&
           inside(row.arousal, kMoodArousalMin, kMoodArousalMax) && inside(row.energy, kMoodEnergyMin, kMoodEnergyMax);
}

/* The state a write starts from: the row as loaded, with the instant the elapsed-time step is measured from. */
struct Loaded {
    MoodState state;
    core::Timestamp updated_at;
};

/* The next state: the step and the signal on top of the current one, every component clamped at its bound. A clamped
   value cannot leave the range, whatever the signal asked for. */
MoodState moved_from(const MoodState& state, MoodSignal step, MoodSignal signal) {
    MoodState next;
    next.valence = std::clamp(state.valence + step.valence + signal.valence, kMoodValenceMin, kMoodValenceMax);
    next.arousal = std::clamp(state.arousal + step.arousal + signal.arousal, kMoodArousalMin, kMoodArousalMax);
    next.energy = std::clamp(state.energy + step.energy + signal.energy, kMoodEnergyMin, kMoodEnergyMax);
    return next;
}

void warn_invalid(std::string_view why, const core::TraceId& trace_id, core::ChatId chat_id) {
    const core::Error error{core::ErrorCode::mood_state_invalid, std::string{why}, trace_id};
    tel::Warn("brain: mood unavailable chat_id={} trace_id={} code={} ({}) — {}; {}", chat_id, trace_id,
              static_cast<int>(error.code), error.code_name(), error.message, kFallbackNote);
}

/* ponytail: the load and the write are two store calls, so two updates of one chat at the same instant lose one — Brain's one lane serialises a chat's turns; an update-and-return in the store when a second writer appears. */
class MoodEngine final : public IMoodEngine {
public:
    MoodEngine(std::shared_ptr<core::IMemoryStore> store, std::shared_ptr<core::ITelemetry> telemetry, timestamp_fn now)
        : store_(std::move(store)),
          telemetry_(std::move(telemetry)),
          now_(std::move(now)) {}

    [[nodiscard]] tasks::Task<MoodState> state(core::TraceId trace_id, core::ChatId chat_id) override {
        auto loaded = co_await load(trace_id, chat_id);
        const MoodState answer = loaded ? loaded->state : kBaseline;
        telemetry_->set_mood(answer.label(), answer.valence, answer.arousal, answer.energy);
        co_return answer;
    }

    [[nodiscard]] tasks::Task<std::expected<MoodState, core::Error>>
    update(core::TraceId trace_id, core::ChatId chat_id, MoodSignal signal) override {
        auto loaded = co_await load(trace_id, chat_id);
        /* The store keeps whole seconds, so the instant the engine writes is the instant it read back next time: a
           sub-second remainder would make every elapsed step a second short. */
        const core::Timestamp now = std::chrono::floor<std::chrono::seconds>(now_());
        MoodState base = kBaseline;
        std::chrono::milliseconds elapsed{0};
        if (loaded) {
            base = loaded->state;
            elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - loaded->updated_at);
        }
        const MoodState next = moved_from(base, return_toward_baseline(base, elapsed), signal);
        auto saved = co_await store_->save_mood_state(trace_id, core::MoodRecord{.chat_id = chat_id,
                                                                                 .valence = next.valence,
                                                                                 .arousal = next.arousal,
                                                                                 .energy = next.energy,
                                                                                 .updated_at = now});
        if (!saved) co_return std::unexpected(saved.error());
        telemetry_->mood_update(next.label());
        telemetry_->set_mood(next.label(), next.valence, next.arousal, next.energy);
        tel::Debug("brain: mood updated chat_id={} label={} valence={:.3f} arousal={:.3f} energy={:.3f}", chat_id,
                   core::mood_label_name(next.label()), next.valence, next.arousal, next.energy);
        co_return next;
    }

private:
    /* The row's state, or nothing for a chat that has none and for a row this build cannot use (one Warn). Every read
       counts `mood_state_load_total`, so an update's own load is in the same series as a prompt's. */
    [[nodiscard]] tasks::Task<std::optional<Loaded>> load(core::TraceId trace_id, core::ChatId chat_id) {
        auto read = co_await store_->mood_state(trace_id, chat_id);
        telemetry_->mood_state_load();
        if (!read) {
            warn_invalid("the state could not be read", trace_id, chat_id);
            co_return std::nullopt;
        }
        if (!*read) co_return std::nullopt;
        if (!usable(**read)) {
            warn_invalid("the stored state is out of bounds", trace_id, chat_id);
            co_return std::nullopt;
        }
        const auto& row = **read;
        co_return Loaded{.state = MoodState{.valence = row.valence, .arousal = row.arousal, .energy = row.energy},
                         .updated_at = row.updated_at};
    }

    std::shared_ptr<core::IMemoryStore> store_;
    std::shared_ptr<core::ITelemetry> telemetry_;
    timestamp_fn now_;
};

} // namespace

core::MoodLabel MoodState::label() const noexcept {
    if (valence >= kMoodHappyValence) return core::MoodLabel::happy;
    if (valence <= kMoodSadValence) return core::MoodLabel::sad;
    return core::MoodLabel::neutral;
}

MoodSignal return_toward_baseline(const MoodState& state, std::chrono::milliseconds elapsed) noexcept {
    if (elapsed <= std::chrono::milliseconds::zero()) return {};
    const double fraction =
        std::min(1.0, static_cast<double>(elapsed.count()) / static_cast<double>(kMoodRelaxWindow.count()));
    return MoodSignal{.valence = (kBaseline.valence - state.valence) * fraction,
                      .arousal = (kBaseline.arousal - state.arousal) * fraction,
                      .energy = (kBaseline.energy - state.energy) * fraction};
}

std::unique_ptr<IMoodEngine> create_mood_engine(std::shared_ptr<core::IMemoryStore> store,
                                                std::shared_ptr<core::ITelemetry> telemetry, timestamp_fn now) {
    return std::make_unique<MoodEngine>(std::move(store), std::move(telemetry), std::move(now));
}

} // namespace aw::smlq_sfw::brain
