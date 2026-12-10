/** @file budget_prompt_builder.hpp BudgetPromptBuilder — the production prompt: the persona, the sections that
    fit, the recent window and the current message */

#ifndef BRAIN_SRC_PROMPT_BUDGET_PROMPT_BUILDER_HPP
#define BRAIN_SRC_PROMPT_BUDGET_PROMPT_BUILDER_HPP

#include "brain/prompt_builder.hpp"

namespace aw::smlq_sfw::brain {

/* Builds the one prompt this phase sends: the persona, the optional sections that fit (the semantic excerpts, the
   known facts and the approved style examples), the newest stored window and the current message, plus the burst's
   earlier messages as context. Nothing is cut mid-item except the two fixed sections, whose caps are the contract. */
class BudgetPromptBuilder final : public IPromptBuilder {
public:
    [[nodiscard]] PromptResult build(const PromptRequest& request) const override;
};

} // namespace aw::smlq_sfw::brain

#endif // BRAIN_SRC_PROMPT_BUDGET_PROMPT_BUILDER_HPP
