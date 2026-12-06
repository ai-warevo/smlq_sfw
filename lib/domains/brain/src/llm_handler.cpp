#include "llm_handler.hpp"

#include "telemetry/logger.hpp"

#include <aw/tpl/operation_canceled_exception.hpp>

#include <fmt/core.h>

#include <utility>

namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::brain {

aw::tpl::threading::tasks::Task<void> LlmHandler::handle(core::channel::MessageReceivedEvent evt,
                                                         aw::tpl::threading::CancellationToken cancel) {
    const auto trace = evt.trace_id;
    const auto chat_id = evt.message.chat_id;
    const auto message_id = evt.message.message_id;
    const auto started = now();
    tel::Trace("brain: llm start trace={} chat={}", trace, chat_id);

    /* The typing indicator first, then the presence pause the echo already had: the reply reads as typed, not
       as a machine answering in 40 milliseconds. */
    bus_->publish(core::channel::SendTypingCommand{trace, chat_id});
    const auto delay_ms = delay_policy_->pick();
    try {
        co_await sleep_(delay_ms, cancel);
    } catch (const aw::tpl::OperationCanceledException&) {
        tel::Debug("brain: llm cancelled during the presence pause trace={}", trace);
        co_return;
    }
    if (cancel.is_cancellation_requested()) co_return;

    core::llm::GenerateRequest request;
    request.trace_id = trace;
    request.messages = {{std::string{"system"}, system_prompt_}, {std::string{"user"}, evt.message.text}};
    auto result = co_await llm_->generate(std::move(request), cancel);
    /* The generation may have returned just as stop() cancelled; never publish once shutdown began. */
    if (cancel.is_cancellation_requested()) co_return;

    core::channel::SendMessageCommand cmd;
    cmd.trace_id = trace;
    cmd.message.chat_id = chat_id;
    cmd.message.reply_to_message_id = message_id;
    if (result) {
        cmd.message.text = std::move(result->reply);
        tel::Info("brain: llm reply trace={} chat={} reply_len={} prompt_tokens={} completion_tokens={} actions={}",
                  trace, chat_id, cmd.message.text.size(), result->prompt_tokens, result->completion_tokens,
                  result->actions.size());
    } else {
        const auto& error = result.error();
        tel::Error("brain: llm failed trace={} chat={} code={}: {}", trace, chat_id, error.code_name(), error.message);
        cmd.message.text = std::string{kFallbackReply};
    }
    bus_->publish(cmd);
    telemetry_->observe_processing(now() - started);
    co_return;
}

} // namespace aw::smlq_sfw::brain
