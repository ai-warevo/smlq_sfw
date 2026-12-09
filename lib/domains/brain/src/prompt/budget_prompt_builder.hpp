/** @file budget_prompt_builder.hpp BudgetPromptBuilder — the production prompt: system, recent window, current */

#ifndef BRAIN_SRC_PROMPT_BUDGET_PROMPT_BUILDER_HPP
#define BRAIN_SRC_PROMPT_BUDGET_PROMPT_BUILDER_HPP

#include "brain/prompt_builder.hpp"

namespace aw::smlq_sfw::brain {

/* Builds the one prompt this phase sends: the system text, the newest stored window that fits and the current
   message, plus the burst's earlier messages as context. Nothing is cut mid-message except the two fixed sections,
   whose caps are the contract. */
class BudgetPromptBuilder final : public IPromptBuilder {
public:
    [[nodiscard]] PromptResult build(const PromptRequest& request) const override;
};

} // namespace aw::smlq_sfw::brain

#endif // BRAIN_SRC_PROMPT_BUDGET_PROMPT_BUILDER_HPP
