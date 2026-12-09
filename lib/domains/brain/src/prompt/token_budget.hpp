/** @file token_budget.hpp estimate_tokens, truncate_head, truncate_tail — the prompt's one token arithmetic */

#ifndef BRAIN_SRC_PROMPT_TOKEN_BUDGET_HPP
#define BRAIN_SRC_PROMPT_TOKEN_BUDGET_HPP

#include <cstddef>
#include <string>
#include <string_view>

namespace aw::smlq_sfw::brain::detail {

/* The estimate the budget is spent in: one token per three UTF-8 bytes, rounded up. No tokenizer runs in this
   process, so the number must over-count rather than under-count — English is ~4 bytes/token and Russian ~6, so
   three is a safe ceiling on both. */
/* ponytail: a byte estimate, not a tokenizer — a SentencePiece model if the budget ever binds. */
[[nodiscard]] std::size_t estimate_tokens(std::string_view text) noexcept;

/* The longest prefix (or suffix) worth at most `tokens`, cut on a UTF-8 boundary so no reply is built from half a
   character. The whole text when it fits. */
[[nodiscard]] std::string truncate_head(std::string_view text, std::size_t tokens);
[[nodiscard]] std::string truncate_tail(std::string_view text, std::size_t tokens);

} // namespace aw::smlq_sfw::brain::detail

#endif // BRAIN_SRC_PROMPT_TOKEN_BUDGET_HPP
