/** @file llm_handler.cpp The reply rule: one burst, one typing indicator and presence pause, the bounded prompt,
    one generation, the reply or the fallback */

#include "handlers/llm_handler.hpp"

#include "telemetry/logger.hpp"

#include <aw/tpl/operation_canceled_exception.hpp>

#include <fmt/core.h>

#include <utility>

namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::brain {
namespace {

/* `llm_unavailable` and any code outside the `ILLMClient` contract (ARCHITECTURE § Event Flow) both mean that no
   usable reply arrived, which is what the label already says. */
core::LlmStatus llm_status(core::ErrorCode code) {
    switch (code) {
    case core::ErrorCode::llm_timeout:
        return core::LlmStatus::timeout;
    case core::ErrorCode::llm_rate_limited:
        return core::LlmStatus::rate_limited;
    case core::ErrorCode::llm_invalid_response:
        return core::LlmStatus::invalid_response;
    default:
        return core::LlmStatus::unavailable;
    }
}

} // namespace

aw::tpl::threading::tasks::Task<void> LlmHandler::handle(core::channel::MessageReceivedEvent evt,
                                                         aw::tpl::threading::CancellationToken cancel) {
    std::deque<core::channel::MessageReceivedEvent> batch;
    batch.push_back(std::move(evt));
    co_await handle_batch(std::move(batch), cancel);
}

/* One burst, one answer. The typing indicator and the presence pause happen once, then the newest stored window and
   the burst are turned into the bounded prompt, and the model is asked once for the last message. The earlier
   messages of the burst are context: the husband who sends three messages gets one reply. */
aw::tpl::threading::tasks::Task<void> LlmHandler::handle_batch(std::deque<core::channel::MessageReceivedEvent> batch,
                                                               aw::tpl::threading::CancellationToken cancel) {
    if (batch.empty()) co_return;
    const auto trace = batch.back().trace_id;
    const auto chat_id = batch.back().message.chat_id;
    const auto message_id = batch.back().message.message_id;
    const auto started = now();
    tel::Trace("brain: llm start trace={} chat={} burst={}", trace, chat_id, batch.size());

    /* The typing indicator first, then the presence pause the echo already had: the reply reads as typed, not as a
       machine answering in 40 milliseconds. One of each per burst. */
    bus_->publish(core::channel::SendTypingCommand{trace, chat_id});
    const auto delay_ms = delay_policy_->pick();
    try {
        co_await sleep_(delay_ms, cancel);
    } catch (const aw::tpl::OperationCanceledException&) {
        tel::Debug("brain: llm cancelled during the presence pause trace={}", trace);
        co_return;
    }
    if (cancel.is_cancellation_requested()) co_return;

    /* After the pause, so a save the writer is still finishing for the previous turn has landed. A failed read is
       the store's own Error line and counter; the reply goes out with the system text and the burst alone. */
    auto history = co_await memory_->recent(trace, chat_id, PromptBudget::recent_message_limit);
    if (!history) {
        tel::Warn("brain: history unavailable trace={} chat={} code={} — answering without it", trace, chat_id,
                  history.error().code_name());
    }
    PromptRequest prompt_request;
    prompt_request.system_prompt = system_prompt_;
    if (history) prompt_request.history = std::move(*history);
    for (auto& evt : batch)
        prompt_request.current.push_back(std::move(evt.message));
    auto prompt = prompt_->build(prompt_request);
    tel::Debug("brain: prompt trace={} messages={} selected={} tokens={} recent_cut={} current_cut={} system_cut={}",
               trace, prompt.messages.size(), prompt.record.selected_message_ids.size(), prompt.record.estimated_tokens,
               prompt.record.recent_truncated, prompt.record.current_truncated, prompt.record.system_truncated);

    core::llm::GenerateRequest request;
    request.trace_id = trace;
    request.messages = std::move(prompt.messages);
    const auto generation_started = now();
    auto result = co_await llm_->generate(std::move(request), cancel);
    /* Reported before the shutdown check: the completion happened even when its reply must not be published. */
    telemetry_->observe_llm_generation(now() - generation_started);
    telemetry_->llm_request(result ? core::LlmStatus::ok : llm_status(result.error().code));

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
    /* The generation may have returned just as stop() cancelled; never publish once shutdown began. The check and
       the publish are not atomic — a stop that lands between them still puts one command on the bus — which is the
       contract, not a gap a lock here could close: the composition root drains once more after stop() returned, so
       that command reaches a consumer that is still alive. */
    if (cancel.is_cancellation_requested()) co_return;
    bus_->publish(cmd);
    telemetry_->observe_processing(now() - started);
    co_return;
}

} // namespace aw::smlq_sfw::brain
