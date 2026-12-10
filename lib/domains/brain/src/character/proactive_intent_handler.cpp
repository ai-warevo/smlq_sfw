/** @file proactive_intent_handler.cpp The intent's activity gate, the one turn it becomes, and the accounting of what
    was sent and what was suppressed */

#include "character/proactive_intent_handler.hpp"

#include "telemetry/logger.hpp"

#include <chrono>
#include <string>
#include <utility>

namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::brain {
namespace {

/* How fresh his newest message has to be for the chat to be his to continue: the reply path answers what it has just
   received, and writing first on top of that would talk over it. Half an hour is a conversation, not a ping. */
/* ponytail: the window is a constant — `presence.chatting_window_min` when the presence phase lands. */
constexpr std::chrono::minutes kActivityWindow{30};

/* Whether the chat's newest message is his and recent enough that the next word is the reply path's to say. A message
   newer than the intent — a clock that moved between the tick and this read — counts as recent too. */
[[nodiscard]] bool he_is_talking(const core::MemoryMessage& newest, core::Timestamp due_at) {
    if (newest.direction != core::MessageDirection::incoming) return false;
    return due_at - newest.created_at < kActivityWindow;
}

} // namespace

aw::tpl::threading::tasks::Task<void> ProactiveIntentHandler::handle(core::events::ProactiveIntentEvent intent,
                                                                     aw::tpl::threading::CancellationToken cancel) {
    const auto trace = intent.trace_id;
    /* The intent's own gate, asked before any generation: one bounded read of the chat's newest message. A failed read
       is the store's own Error line, and the turn goes ahead — the store already degrades the prompt it feeds, and a
       transient I/O error must not drop a message the policy allowed. */
    auto newest = co_await memory_->recent(trace, intent.chat_id, 1);
    if (!newest) {
        tel::Warn("proactive: activity unknown trace_id={} chat_id={} code={} — writing anyway", trace, intent.chat_id,
                  newest.error().code_name());
    } else if (!newest->empty() && he_is_talking(newest->front(), intent.due_at)) {
        suppress(intent, core::ProactiveSuppression::activity);
        co_return;
    }

    TurnInput input;
    input.trace_id = trace;
    input.chat_id = intent.chat_id;
    input.sequence = intent.sequence;
    input.trigger = TurnTrigger::proactive;
    const auto result = co_await pipeline_->run(std::move(input), cancel);

    switch (result.outcome) {
    case TurnOutcome::published:
        /* The text is the pipeline's and never reaches this line: the trace is what an operator greps by. */
        tel::Info("proactive: sent trace_id={} chat_id={} sequence={}", trace, intent.chat_id, intent.sequence);
        telemetry_->proactive_sent();
        co_return;
    case TurnOutcome::cancelled:
        /* The run is stopping and the turn never published: no message, no counter, nothing to record. */
        co_return;
    case TurnOutcome::failed:
        suppress(intent, core::ProactiveSuppression::resource);
        co_return;
    case TurnOutcome::duplicate:
        suppress(intent, core::ProactiveSuppression::duplicate);
        co_return;
    }
}

void ProactiveIntentHandler::suppress(const core::events::ProactiveIntentEvent& intent,
                                      core::ProactiveSuppression reason) const {
    /* One record and one increment per suppressed occurrence, and never a text: a duplicate is known by its reason, not
       by the words that repeated. */
    tel::Debug("proactive: intent suppressed trace_id={} chat_id={} sequence={} reason={}", intent.trace_id,
               intent.chat_id, intent.sequence, core::proactive_suppression_name(reason));
    telemetry_->proactive_suppressed(reason);
}

} // namespace aw::smlq_sfw::brain
