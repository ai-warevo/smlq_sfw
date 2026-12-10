/** @file llm_handler.hpp LlmHandler — the reply's Handler: one waiting batch becomes one TurnInput, and TurnPipeline
    runs the stages the reply consists of */

#ifndef BRAIN_SRC_LLM_HANDLER_HPP
#define BRAIN_SRC_LLM_HANDLER_HPP
/* Private to brain; hand-written guard because llvm-header-guard only derives guards from include/ paths. */

#include "brain/handler.hpp"
#include "brain/turn_pipeline.hpp"
#include "core/events/channel.hpp"

#include <aw/tpl/threading/cancellation_token.hpp>
#include <aw/tpl/threading/tasks/task.hpp>

#include <deque>
#include <memory>
#include <utility>

namespace aw::smlq_sfw::brain {

/* The reply's Handler and nothing more: one chat's waiting batch is answered once, as one turn. The burst becomes a
   `TurnInput` and `TurnPipeline` runs the typing indicator, the presence pause, the prompt, the generation, the reply
   and its two tails. */
class LlmHandler final : public Handler<core::channel::MessageReceivedEvent> {
public:
    explicit LlmHandler(std::shared_ptr<TurnPipeline> pipeline)
        : pipeline_(std::move(pipeline)) {}

    [[nodiscard]] aw::tpl::threading::tasks::Task<void> handle(core::channel::MessageReceivedEvent evt,
                                                               aw::tpl::threading::CancellationToken cancel) override;
    [[nodiscard]] aw::tpl::threading::tasks::Task<void>
    handle_batch(std::deque<core::channel::MessageReceivedEvent> batch,
                 aw::tpl::threading::CancellationToken cancel) override;

private:
    std::shared_ptr<TurnPipeline> pipeline_;
};

} // namespace aw::smlq_sfw::brain

#endif // BRAIN_SRC_LLM_HANDLER_HPP
