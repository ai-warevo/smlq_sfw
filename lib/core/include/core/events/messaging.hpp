/** @file messaging.hpp commands a channel executes: SendMessageCommand, SendTypingCommand, SetReactionCommand */

#ifndef CORE_EVENTS_MESSAGING_HPP
#define CORE_EVENTS_MESSAGING_HPP

/* Commands — orders Brain publishes for the channel to execute. Exactly one executor subscribes to each; a
   second subscriber is a wiring error, since a command would then run twice. */

#include "core/channel/message.hpp"
#include "core/events/envelope.hpp"
#include "core/types.hpp"

#include <optional>
#include <string>

namespace aw::smlq_sfw::core::channel {

/* Send a message, optionally as a reply. */
struct SendMessageCommand {
    TraceId trace_id;
    OutgoingMessage message;
};
static_assert(events::HasTraceFirst<SendMessageCommand>);

/* Show the typing indicator in a chat; no text is implied. */
struct SendTypingCommand {
    TraceId trace_id;
    ChatId chat_id{};
};
static_assert(events::HasTraceFirst<SendTypingCommand>);

/* Put one reaction on one message. A reaction is not a message: it writes no text and adds nothing to the history,
   and it goes through a command like every other Telegram state change, so the composition root holds no channel
   handle a tool could drive. `emoji` is a single one the command's publisher has already checked against the chat. */
struct SetReactionCommand {
    TraceId trace_id;
    ChatId chat_id{};
    MessageId message_id{};
    std::string emoji;
};
static_assert(events::HasTraceFirst<SetReactionCommand>);

} // namespace aw::smlq_sfw::core::channel

#endif // CORE_EVENTS_MESSAGING_HPP
