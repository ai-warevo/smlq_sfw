/** @file echo_handler.cpp Alpha 1's rule: typing + natural delay + "Echo: " reply — the tests' fixture since Alpha
    2, added by no production factory */

#include "handlers/echo_handler.hpp"

#include "telemetry/logger.hpp"

#include <aw/tpl/operation_canceled_exception.hpp>

#include <fmt/core.h>

namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::brain {

aw::tpl::threading::tasks::Task<void> EchoHandler::handle(core::channel::MessageReceivedEvent evt,
                                                          aw::tpl::threading::CancellationToken cancel) {
    const auto trace = evt.trace_id;
    const auto chat_id = evt.message.chat_id;
    const auto message_id = evt.message.message_id;

    const auto started = now();
    tel::Trace("brain: echo start trace={} chat={}", trace, chat_id);

    /* Typing indicator before the delay. */
    bus_->publish(core::channel::SendTypingCommand{trace, chat_id});
    tel::Debug("brain: published SendTypingCommand trace={}", trace);

    /* A natural-feeling delay without blocking anything; the policy owns range and randomness. */
    const auto delay_ms = delay_policy_->pick();
    tel::Trace("brain: delay {}ms trace={}", delay_ms.count(), trace);
    try {
        co_await sleep_(delay_ms, cancel);
    } catch (const aw::tpl::OperationCanceledException&) {
        tel::Debug("brain: echo cancelled trace={}", trace);
        co_return;
    }

    core::channel::SendMessageCommand cmd;
    cmd.trace_id = trace;
    cmd.message.chat_id = chat_id;
    cmd.message.text = fmt::format("Echo: {}", evt.message.text);
    cmd.message.reply_to_message_id = message_id;

    /* The timer may have fired just as stop() cancelled; never publish once shutdown began. The test and the
       publish cannot be made atomic — a stop that lands between them still puts one command on the bus — which is
       why this is the contract, not a lock: the composition root drains once more after stop() returned, so that
       command reaches a consumer that is still alive. */
    if (cancel.is_cancellation_requested()) co_return;
    bus_->publish(cmd);
    telemetry_->observe_processing(now() - started);
    tel::Info("brain: echo sent trace={} chat={} reply_len={}", trace, chat_id, cmd.message.text.size());
    co_return;
}

} // namespace aw::smlq_sfw::brain
