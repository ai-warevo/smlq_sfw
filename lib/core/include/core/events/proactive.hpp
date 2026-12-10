/** @file proactive.hpp ProactiveIntentEvent, ProactiveTrigger — one approved moment for Brain to write first */

#ifndef CORE_EVENTS_PROACTIVE_HPP
#define CORE_EVENTS_PROACTIVE_HPP

/* An event, not a command: the policy has approved a moment to write first, and the consumer decides what — if
   anything — to send. The bounds that produced it are Brain's own (`brain::ProactivePolicy`), so the only thing that
   crosses the bus is the decision. */

#include "core/events/envelope.hpp"
#include "core/types.hpp"

#include <cstdint>

namespace aw::smlq_sfw::core::events {

/* What asked for the turn. `timer` is the engine's 60-second tick, the one trigger this phase has; a later trigger
   plugs into the same policy and adds its value here, so a suppression is always attributed to a kind. */
enum class ProactiveTrigger : std::uint8_t { timer };

/* One approved moment. `sequence` is the turn's ordering id within the chat — a proactive turn has no message of its
   own, so the engine numbers its intents per chat — and `due_at` is the instant the tick asked at, kept so the log and
   the consumer can say how late the answer is. */
struct ProactiveIntentEvent {
    TraceId trace_id;
    ChatId chat_id{};
    MessageId sequence{};
    ProactiveTrigger reason = ProactiveTrigger::timer;
    Timestamp due_at;
};
static_assert(events::HasTraceFirst<ProactiveIntentEvent>);

} // namespace aw::smlq_sfw::core::events

#endif // CORE_EVENTS_PROACTIVE_HPP
