/** @file token_budget_fuzz.cpp libFuzzer over the prompt budget's byte estimate and its UTF-8-safe head and tail cuts */

#include "prompt/token_budget.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace detail = aw::smlq_sfw::brain::detail;

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    /* The first byte is the budget in tokens, so the fuzzer drives the cut point as well as the text; the rest is the
       prompt. */
    const std::size_t tokens = size == 0 ? 0 : data[0];
    const auto* bytes = reinterpret_cast<const char*>(data);
    const std::string_view text = size == 0 ? std::string_view{} : std::string_view{bytes + 1, size - 1};
    (void)detail::estimate_tokens(text);
    (void)detail::truncate_head(text, tokens);
    (void)detail::truncate_tail(text, tokens);
    return 0;
}
