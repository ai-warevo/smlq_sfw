/** @file turn_handler.hpp TurnHandler — the turn's one Handler: a coarse batch of requests becomes one TurnInput, and
    TurnPipeline runs the stages the turn consists of */

#ifndef BRAIN_SRC_TURN_HANDLER_HPP
#define BRAIN_SRC_TURN_HANDLER_HPP
/* Private to brain; hand-written guard because llvm-header-guard only derives guards from include/ paths. */

#include "brain/handler.hpp"
#include "brain/turn_pipeline.hpp"
#include "core/events/turn.hpp"

#include <aw/tpl/threading/cancellation_token.hpp>
#include <aw/tpl/threading/tasks/task.hpp>

#include <deque>
#include <memory>
#include <utility>

namespace aw::smlq_sfw::brain {

/* The turn's Handler and nothing more: one batch — one chat, one trigger — is answered once, as one turn. Every
   request in it becomes one `TurnInput` and `TurnPipeline` runs the typing indicator, the presence pause, the prompt,
   the generation, the reply and its two tails; the outcome, including a proactive occurrence's suppression, is the
   pipeline's to record, so nothing here interprets it. */
class TurnHandler final : public Handler<core::events::TurnRequestEvent> {
public:
    explicit TurnHandler(std::shared_ptr<TurnPipeline> pipeline)
        : pipeline_(std::move(pipeline)) {}

    [[nodiscard]] aw::tpl::threading::tasks::Task<void> handle(core::events::TurnRequestEvent request,
                                                               aw::tpl::threading::CancellationToken cancel) override;
    [[nodiscard]] aw::tpl::threading::tasks::Task<void>
    handle_batch(std::deque<core::events::TurnRequestEvent> batch,
                 aw::tpl::threading::CancellationToken cancel) override;

private:
    std::shared_ptr<TurnPipeline> pipeline_;
};

} // namespace aw::smlq_sfw::brain

#endif // BRAIN_SRC_TURN_HANDLER_HPP
