/** @file turn.hpp TurnTrigger, TurnRequestEvent and request_for — the one way a turn is asked for */

#ifndef CORE_EVENTS_TURN_HPP
#define CORE_EVENTS_TURN_HPP

/* Brain answers one kind of request whatever asked for it: the channel's accepted message, the engine's proactive
   intent and — with Presence's deferred queue — a turn resumed from the store all become this event, so one handler and
   one lane serve every trigger. Each producer keeps its own name on the bus; the composition root's intake translates
   it, and the two translations live here beside the event, so the contract is pinned by a test and not by the app. */

#include "core/channel/message.hpp"
#include "core/events/channel.hpp"
#include "core/events/envelope.hpp"
#include "core/events/proactive.hpp"

#include <cstdint>
#include <vector>

namespace aw::smlq_sfw::core::events {

/* What asked for the turn, and — beside the chat — what the runner batches by: an inbound burst and a proactive turn of
   one chat are two batches, so one never joins the other's burst. `deferred` is the stored turn Presence resumes. */
enum class TurnTrigger : std::uint8_t { inbound, proactive, deferred };

/* One turn, asked for once. `sequence` is the turn's place in its chat — an inbound burst's is its last message id, an
   intent's is the engine's own numbering — and `messages` is the burst it answers, the last one being what the reply
   answers. A proactive turn carries none: it has nothing to answer, so its instruction is the prompt's. */
struct TurnRequestEvent {
    TraceId trace_id;
    ChatId chat_id{};
    MessageId sequence{};
    TurnTrigger trigger = TurnTrigger::inbound;
    std::vector<channel::IncomingMessage> messages;
};
static_assert(events::HasTraceFirst<TurnRequestEvent>);

/* The channel's accepted message, as the turn that answers it. The trace and the message id are the producer's, carried
   over unchanged: they are what the reply, its log lines and its metrics are found by. */
[[nodiscard]] inline TurnRequestEvent request_for(const channel::MessageReceivedEvent& message) {
    return TurnRequestEvent{.trace_id = message.trace_id,
                            .chat_id = message.message.chat_id,
                            .sequence = message.message.message_id,
                            .trigger = TurnTrigger::inbound,
                            .messages = {message.message}};
}

/* The engine's approved moment, as the turn that fills it: no message, the intent's own sequence as the turn's place. */
[[nodiscard]] inline TurnRequestEvent request_for(const ProactiveIntentEvent& intent) {
    return TurnRequestEvent{.trace_id = intent.trace_id,
                            .chat_id = intent.chat_id,
                            .sequence = intent.sequence,
                            .trigger = TurnTrigger::proactive,
                            .messages = {}};
}

} // namespace aw::smlq_sfw::core::events

#endif // CORE_EVENTS_TURN_HPP
