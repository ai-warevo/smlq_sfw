/** @file token_budget.cpp The prompt's byte-based token estimate and its UTF-8-safe cuts */

#include "token_budget.hpp"

#include <cstddef>
#include <string>
#include <string_view>

namespace aw::smlq_sfw::brain::detail {

namespace {

constexpr std::size_t kBytesPerToken = 3;

bool is_continuation(char byte) {
    return (static_cast<unsigned char>(byte) & 0xC0U) == 0x80U;
}

} // namespace

std::size_t estimate_tokens(std::string_view text) noexcept {
    return (text.size() + kBytesPerToken - 1) / kBytesPerToken;
}

std::string truncate_head(std::string_view text, std::size_t tokens) {
    const std::size_t limit = tokens * kBytesPerToken;
    if (text.size() <= limit) return std::string{text};
    std::size_t cut = limit;
    while (cut > 0 && is_continuation(text.at(cut)))
        --cut;
    return std::string{text.substr(0, cut)};
}

std::string truncate_tail(std::string_view text, std::size_t tokens) {
    const std::size_t limit = tokens * kBytesPerToken;
    if (text.size() <= limit) return std::string{text};
    std::size_t start = text.size() - limit;
    while (start < text.size() && is_continuation(text.at(start)))
        ++start;
    return std::string{text.substr(start)};
}

} // namespace aw::smlq_sfw::brain::detail
