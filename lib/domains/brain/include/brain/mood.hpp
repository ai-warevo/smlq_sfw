/** @file mood.hpp IMoodEngine, MoodState, MoodSignal, return_toward_baseline, parse_mood_delta and the bounds of a
    chat's mood — the bounded emotional state a reply is coloured by */

#ifndef BRAIN_MOOD_HPP
#define BRAIN_MOOD_HPP

/* A mood is a small continuous state per chat, not an emotion taxonomy: three bounded components that a deterministic
   step moves back toward the neutral baseline, and that one bounded signal may additionally move. The engine clamps
   every result, so neither a model's suggestion nor an arithmetic slip can leave the bounds. The label is derived from
   the valence and is the only part that becomes a metric or a log line; the components live in the row and the prompt
   and nowhere else.

   The state persists in `mood_state`, one row per chat, through `core::IMemoryStore`: one contact's conversation never
   moves the husband's mood. A chat with no row is the baseline, never an error, and a row this build cannot use is one
   Warn and the baseline — a reply is never held up by a mood. */

#include "core/storage/memory_store.hpp"
#include "core/telemetry/itelemetry.hpp"
#include "core/types.hpp"

#include <aw/tpl/threading/tasks/task.hpp>

#include <chrono>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <string_view>

namespace aw::smlq_sfw::brain {

/* The bounds are code, not configuration: a mood's range is part of what it means, not an operator's dial. */
inline constexpr double kMoodValenceMin = -1.0;
inline constexpr double kMoodValenceMax = 1.0;
inline constexpr double kMoodArousalMin = 0.0;
inline constexpr double kMoodArousalMax = 1.0;
inline constexpr double kMoodEnergyMin = 0.0;
inline constexpr double kMoodEnergyMax = 1.0;

/* The label's two thresholds on the valence: inside them the state is neutral, so a small move is not a mood swing.
   Pinned by test_mood.cpp and docs/MEMORY.md. */
inline constexpr double kMoodHappyValence = 0.2;
inline constexpr double kMoodSadValence = -0.2;

/* How much quiet returns a state to the baseline: at this much elapsed time the step closes the whole gap, and
   `return_toward_baseline` is a plain fraction of the way, not an exponential. */
inline constexpr std::chrono::milliseconds kMoodRelaxWindow{std::chrono::hours{1}};

/* The most one model proposal may move a component. The schema the adapter sends says the same ±1, and a field
   outside it is refused rather than clamped: a five-point swing is not a mood, it is an answer that ignored its
   schema. Pinned by test_mood_delta.cpp and docs/MEMORY.md. */
inline constexpr double kMoodDeltaLimit = 1.0;

/* One chat's mood. The defaults are the neutral baseline — the component's own midpoint, valence 0 being the
   neutral label — so a chat that has no row yet answers this value. */
struct MoodState {
    double valence = 0.0;
    double arousal = 0.5;
    double energy = 0.5;

    /* The band the valence is in: the only part of a state that becomes a metric label or a log field. */
    [[nodiscard]] core::MoodLabel label() const noexcept;
};

/* One move a single update applies. Components are finite; an over-range one is not refused, it is clamped with the
   state, so a signal can ask to leave the bounds and simply cannot. Task 087's model proposal is the same type. */
struct MoodSignal {
    double valence = 0.0;
    double arousal = 0.0;
    double energy = 0.0;
};

/* The model's proposal as a signal, or the one reason it is not one. The answer holds exactly the three deltas, each
   a finite number inside ±kMoodDeltaLimit — the schema's own bound, checked here too because a server may ignore its
   schema — and the whole answer is accepted or refused as a unit. The move it becomes is still clamped by the engine:
   the model proposes, the engine decides. */
[[nodiscard]] std::expected<MoodSignal, std::string_view> parse_mood_delta(std::string_view answer);

/* The deterministic half of an update: each component closes `elapsed / kMoodRelaxWindow` of its gap to the baseline,
   at most all of it. A non-positive elapsed — a first update, or a clock that moved back — is no step at all. The same
   state and the same elapsed always answer the same signal. */
[[nodiscard]] MoodSignal return_toward_baseline(const MoodState& state, std::chrono::milliseconds elapsed) noexcept;

/* The wall clock the step is measured on; the composition root passes the real one, a test a hand-set one. */
using timestamp_fn = std::function<core::Timestamp()>;

/* The mood of one chat over the store. `state` never fails — the engine owns the fallback, one Warn for a row it
   cannot use — while `update` can: the write is I/O, and a failed write changes nothing and moves no counter. Both are
   safe to call while records are written: the engine holds no state of its own, and the store serialises its
   statements. */
class IMoodEngine {
public:
    virtual ~IMoodEngine() = default;

    /* The chat's state: the stored one, or the neutral baseline when the chat has none or the row is not one this
       build can use. One `mood_state_load_total`. */
    [[nodiscard]] virtual aw::tpl::threading::tasks::Task<MoodState> state(core::TraceId trace_id,
                                                                           core::ChatId chat_id) = 0;

    /* One accepted message's step: return toward the baseline for the time since the stored state on the injected
       clock, add `signal`, clamp every component, write the row with the current instant and answer the state. One
       `mood_updates_total` by the label the state was left in. */
    [[nodiscard]] virtual aw::tpl::threading::tasks::Task<std::expected<MoodState, core::Error>>
    update(core::TraceId trace_id, core::ChatId chat_id, MoodSignal signal) = 0;
};

/* The engine over the store. `now` is never empty. */
[[nodiscard]] std::unique_ptr<IMoodEngine> create_mood_engine(std::shared_ptr<core::IMemoryStore> store,
                                                              std::shared_ptr<core::ITelemetry> telemetry,
                                                              timestamp_fn now);

} // namespace aw::smlq_sfw::brain

#endif // BRAIN_MOOD_HPP
