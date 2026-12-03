#ifndef CORE_CHANNEL_EVENTS_HPP
#define CORE_CHANNEL_EVENTS_HPP

#include "core/channel/message.hpp"
#include "core/error.hpp"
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

/* Terminal channel failure (logout, TDLib closed): the channel will not recover, the process should exit.
   Raised at most once per channel and never for a voluntary stop(). */
struct ChannelErrorEvent {
    ErrorCode code = ErrorCode::channel_connection_fail;
    std::string message;
};

struct SendTypingCommand {
    TraceId trace_id;
    ChatId chat_id{};
};

} // namespace aw::smlq_sfw::core::channel

#endif // CORE_CHANNEL_EVENTS_HPP
