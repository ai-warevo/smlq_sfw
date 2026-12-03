#ifndef CORE_CHANNEL_EVENTS_HPP
#define CORE_CHANNEL_EVENTS_HPP

#include "core/channel/message.hpp"
#include "core/types.hpp"

namespace aw::smlq_sfw::core::channel {

struct MessageReceivedEvent {
    TraceId trace_id;
    IncomingMessage message;
};

struct SendMessageCommand {
    TraceId trace_id;
    OutgoingMessage message;
};

struct SendTypingCommand {
    TraceId trace_id;
    ChatId chat_id{};
};

} // namespace aw::smlq_sfw::core::channel

#endif // CORE_CHANNEL_EVENTS_HPP
