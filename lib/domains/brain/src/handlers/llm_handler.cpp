/** @file llm_handler.cpp The reply's Handler: the waiting batch as one TurnInput, handed to TurnPipeline */

#include "handlers/llm_handler.hpp"

#include <utility>

namespace aw::smlq_sfw::brain {

aw::tpl::threading::tasks::Task<void> LlmHandler::handle(core::channel::MessageReceivedEvent evt,
                                                         aw::tpl::threading::CancellationToken cancel) {
    std::deque<core::channel::MessageReceivedEvent> batch;
    batch.push_back(std::move(evt));
    co_await handle_batch(std::move(batch), cancel);
}

/* One batch, one turn: the trace comes from the last message — the one the reply answers — and the messages move into
   the input in the order the runner sorted them. */
aw::tpl::threading::tasks::Task<void> LlmHandler::handle_batch(std::deque<core::channel::MessageReceivedEvent> batch,
                                                               aw::tpl::threading::CancellationToken cancel) {
    if (batch.empty()) co_return;
    TurnInput input;
    input.trace_id = batch.back().trace_id;
    input.chat_id = batch.back().message.chat_id;
    input.sequence = batch.back().message.message_id;
    input.trigger = TurnTrigger::inbound;
    input.current.reserve(batch.size());
    for (auto& evt : batch)
        input.current.push_back(std::move(evt.message));
    /* The result says whether the turn published; the reply path reads nothing from it yet — task 090 records a
       proactive turn's suppression from it — so it is taken and dropped here. */
    [[maybe_unused]] const auto result = co_await pipeline_->run(std::move(input), cancel);
}

} // namespace aw::smlq_sfw::brain
