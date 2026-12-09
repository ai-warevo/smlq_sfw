/** @file channel.hpp events a channel publishes: MessageReceivedEvent, ChannelErrorEvent, ChannelStoppedEvent */

#ifndef CORE_EVENTS_CHANNEL_HPP
#define CORE_EVENTS_CHANNEL_HPP

/* Events — facts a channel publishes about the conversation and about itself. Any number of consumers may
   subscribe; the publisher does not wait for them. The commands a channel executes live in messaging.hpp. */

#include "core/channel/message.hpp"
#include "core/error.hpp"
#include "core/events/envelope.hpp"
#include "core/types.hpp"

namespace aw::smlq_sfw::core::channel {

/* A message arrived from Telegram and passed the channel's filter. */
struct MessageReceivedEvent {
    TraceId trace_id;
    IncomingMessage message;
};
static_assert(events::HasTraceFirst<MessageReceivedEvent>);

/* A message this process sent reached Telegram. Published from the send outcome, so it is the only place the bot's
   own Telegram message id and date exist: a reply is persisted with the id Telegram assigned it, never a synthetic
   one. A failed send publishes nothing — an undelivered reply is not history. */
struct MessageSentEvent {
    TraceId trace_id;
    ChatId chat_id{};
    MessageId message_id{};
    UserId sender_user_id{};
    Timestamp sent_at;
    std::string text;
};
static_assert(events::HasTraceFirst<MessageSentEvent>);

/* Terminal channel failure (logout, TDLib closed, credentials rejected): the channel will not recover and the
   process should exit. Raised at most once per channel and never for a voluntary stop(). The consumer is the
   runtime, not Brain: Brain cannot act on it, only the composition root can. */
struct ChannelErrorEvent {
    TraceId trace_id;
    ErrorCode code = ErrorCode::channel_connection_fail;
    std::string message;
};
static_assert(events::HasTraceFirst<ChannelErrorEvent>);

/* The channel stopped, by request or because it is going away, and will publish and accept nothing more. Unlike
   ChannelErrorEvent this is an orderly fact: a consumer uses it to tell "the channel died" from "shutdown
   began", and to know no further SendMessageCommand will be executed. */
struct ChannelStoppedEvent {
    TraceId trace_id;
};
static_assert(events::HasTraceFirst<ChannelStoppedEvent>);

} // namespace aw::smlq_sfw::core::channel

#endif // CORE_EVENTS_CHANNEL_HPP
