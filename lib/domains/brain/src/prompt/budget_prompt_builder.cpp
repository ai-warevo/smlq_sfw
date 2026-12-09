/** @file budget_prompt_builder.cpp The budget arithmetic: fixed sections capped, the window cut oldest-first by
    whole messages, the current message as the tail */

#include "budget_prompt_builder.hpp"

#include "prompt/token_budget.hpp"

#include <algorithm>
#include <ranges>
#include <cstddef>
#include <utility>
#include <vector>

namespace aw::smlq_sfw::brain {

namespace {

/* One context turn, in chronological order. */
struct Candidate {
    core::MessageId message_id;
    const char* role;
    std::string text;
};

} // namespace

PromptResult BudgetPromptBuilder::build(const PromptRequest& request) const {
    PromptResult result;

    const auto system_text = detail::truncate_head(request.system_prompt, PromptBudget::system_tokens);
    result.record.system_truncated = detail::estimate_tokens(request.system_prompt) > PromptBudget::system_tokens;
    result.messages.push_back(core::llm::ChatMessage{.role = "system", .content = system_text});
    result.record.estimated_tokens += detail::estimate_tokens(system_text);

    /* The runner always hands the handler a non-empty burst; the guard keeps a misuse from reading past the end. */
    if (request.current.empty()) return result;

    const auto& current = request.current.back();
    const auto current_text = detail::truncate_tail(current.text, PromptBudget::current_message_tokens);
    result.record.current_truncated = detail::estimate_tokens(current.text) > PromptBudget::current_message_tokens;

    const auto is_current = [&](core::MessageId id) {
        return std::ranges::any_of(request.current, [id](const auto& message) { return message.message_id == id; });
    };

    /* Oldest first: the stored window without the burst (the writer may already have stored those messages), then
       the burst's earlier messages. The last message is the one being answered and is added separately. */
    std::vector<Candidate> candidates;
    for (const auto& message : std::views::reverse(request.history)) {
        if (is_current(message.message_id)) continue;
        candidates.push_back(
            Candidate{.message_id = message.message_id,
                      .role = message.direction == core::MessageDirection::outgoing ? "assistant" : "user",
                      .text = message.text});
    }
    for (std::size_t index = 0; index + 1 < request.current.size(); ++index) {
        candidates.push_back(Candidate{.message_id = request.current.at(index).message_id,
                                       .role = "user",
                                       .text = request.current.at(index).text});
    }

    /* The newest suffix that fits, whole messages only: a section with no room is dropped whole, never cut. The
       section cap is this phase's, and can never exceed what the fixed sections leave. */
    const std::size_t budget = std::min(PromptBudget::recent_context_tokens, PromptBudget::optional_tokens);
    std::size_t start = candidates.size();
    std::size_t used = 0;
    while (start > 0) {
        const std::size_t tokens = detail::estimate_tokens(candidates.at(start - 1).text);
        if (used + tokens > budget) break;
        used += tokens;
        --start;
    }
    result.record.recent_truncated = start > 0;

    for (std::size_t index = start; index < candidates.size(); ++index) {
        const auto& candidate = candidates.at(index);
        result.messages.push_back(core::llm::ChatMessage{.role = candidate.role, .content = candidate.text});
        result.record.selected_message_ids.push_back(candidate.message_id);
    }
    result.messages.push_back(core::llm::ChatMessage{.role = "user", .content = current_text});
    result.record.selected_message_ids.push_back(current.message_id);

    result.record.estimated_tokens += used + detail::estimate_tokens(current_text);
    return result;
}

} // namespace aw::smlq_sfw::brain
