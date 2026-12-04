#ifndef CORE_CHANNEL_ICHANNEL_HPP
#define CORE_CHANNEL_ICHANNEL_HPP

#include <aw/tpl/threading/tasks/task.hpp>

#include "core/channel/message.hpp"

namespace aw::smlq_sfw::core::channel {

class IChannel {
public:
    virtual ~IChannel() = default;

    /* Both are single-shot and safe to call from any thread, repeatedly and concurrently: a repeated call is a
       logged no-op, and stop() waits for a start() still in flight. A channel cannot be started again once it
       stopped. */
    virtual aw::tpl::threading::tasks::Task<void> start() = 0;
    virtual aw::tpl::threading::tasks::Task<void> stop() = 0;

    // NOLINTNEXTLINE(performance-unnecessary-value-param) -- coroutine requirement
    virtual aw::tpl::threading::tasks::Task<void> send(OutgoingMessage message, TraceId trace_id) = 0;

    virtual aw::tpl::threading::tasks::Task<void> send_typing(ChatId chat_id, TraceId trace_id) = 0;
};

} // namespace aw::smlq_sfw::core::channel

#endif // CORE_CHANNEL_ICHANNEL_HPP
