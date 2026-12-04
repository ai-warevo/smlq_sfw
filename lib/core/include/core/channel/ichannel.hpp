#ifndef CORE_CHANNEL_ICHANNEL_HPP
#define CORE_CHANNEL_ICHANNEL_HPP

#include <aw/tpl/threading/tasks/task.hpp>

#include "core/channel/message.hpp"

namespace aw::smlq_sfw::core::channel {

/* Lifecycle only. Traffic crosses the boundary on the event bus: a channel publishes MessageReceivedEvent and
   ChannelErrorEvent and subscribes to SendMessageCommand / SendTypingCommand, so every outbound message is visible
   on the bus exactly once and a channel cannot be driven around it. */
class IChannel {
public:
    virtual ~IChannel() = default;

    /* Both are single-shot and safe to call from any thread, repeatedly and concurrently: a repeated call is a
        logged no-op, and stop() waits for a start() still in flight. A channel cannot be started again once it
        stopped. */
    virtual aw::tpl::threading::tasks::Task<void> start() = 0;
    virtual aw::tpl::threading::tasks::Task<void> stop() = 0;
};

} // namespace aw::smlq_sfw::core::channel

#endif // CORE_CHANNEL_ICHANNEL_HPP
