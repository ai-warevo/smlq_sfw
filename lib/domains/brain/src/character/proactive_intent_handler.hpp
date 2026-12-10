/** @file proactive_intent_handler.hpp ProactiveIntentHandler — the intent's Handler: the gate before a proactive turn,
    the one turn through TurnPipeline, and the suppression a refused or failed one records */

#ifndef BRAIN_SRC_PROACTIVE_INTENT_HANDLER_HPP
#define BRAIN_SRC_PROACTIVE_INTENT_HANDLER_HPP
/* Private to brain; hand-written guard because llvm-header-guard only derives guards from include/ paths. */

#include "brain/handler.hpp"
#include "brain/turn_pipeline.hpp"
#include "core/events/proactive.hpp"
#include "core/storage/memory_store.hpp"
#include "core/telemetry/itelemetry.hpp"

#include <aw/tpl/threading/cancellation_token.hpp>
#include <aw/tpl/threading/tasks/task.hpp>

#include <memory>
#include <utility>

namespace aw::smlq_sfw::brain {

/* What an allowed intent becomes: one message from the same `TurnPipeline` a reply uses. The gates that are the
   intent's own live here — he is talking, so the conversation is the reply path's to continue — because a turn knows
   nothing about writing first; the rest are the turn's, and all of them arrive as its outcome. A suppression is final
   for that occurrence (a missed proactive message is not a backlog): one counter, one record with the trace, and no
   message. The pipeline is the one `create_orchestrator` builds for the reply, so a later trigger's producer is
   another publisher of this intent and not another copy of these stages. */
class ProactiveIntentHandler final : public Handler<core::events::ProactiveIntentEvent> {
public:
    ProactiveIntentHandler(std::shared_ptr<TurnPipeline> pipeline, std::shared_ptr<core::IMemoryStore> memory,
                           std::shared_ptr<core::ITelemetry> telemetry)
        : pipeline_(std::move(pipeline)),
          memory_(std::move(memory)),
          telemetry_(std::move(telemetry)) {}

    /* The intent, answered once: the activity gate, then the turn. A turn that shutdown cancelled is not a failure and
       not a suppression — it is the normal way out of a stopping run. */
    [[nodiscard]] aw::tpl::threading::tasks::Task<void> handle(core::events::ProactiveIntentEvent intent,
                                                               aw::tpl::threading::CancellationToken cancel) override;

private:
    /* The one record a suppressed occurrence leaves: the reason and the trace, counted once and never the text. */
    void suppress(const core::events::ProactiveIntentEvent& intent, core::ProactiveSuppression reason) const;

    std::shared_ptr<TurnPipeline> pipeline_;
    /* Read for nothing but the chat's newest message, which is what "he is talking" means. */
    std::shared_ptr<core::IMemoryStore> memory_;
    std::shared_ptr<core::ITelemetry> telemetry_;
};

} // namespace aw::smlq_sfw::brain

#endif // BRAIN_SRC_PROACTIVE_INTENT_HANDLER_HPP
