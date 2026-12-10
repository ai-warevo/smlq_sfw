/** @file reply_style.hpp ReplyStyle, typo_draw_fn, kTypoDrawRange — the reply's small, deliberate imperfections */

#ifndef BRAIN_SRC_REPLY_STYLE_HPP
#define BRAIN_SRC_REPLY_STYLE_HPP
/* Private to brain; hand-written guard because llvm-header-guard only derives guards from include/ paths. */

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <utility>

namespace aw::smlq_sfw::brain {

/* What the two typo passes draw: one value uniformly in [0, kTypoDrawRange). Injected, so a test scripts the exact
   draws and a 2 % rate is pinned instead of sampled; production is one generator behind a mutex, because a handler's
   lane may be served from more than one pool thread and std::mt19937_64 is not thread-safe. */
using typo_draw_fn = std::function<std::uint32_t()>;

/* The range a draw answers in, 1,000 values: the two rates are 20 of them, 2 % each. A reply carries at most one
   swap and at most one substitution, so the texture stays an imperfection and never a garbled sentence. */
inline constexpr std::uint32_t kTypoDrawRange = 1000;

/* The reply as a person would have typed it: one adjacent-code-point swap and one keyboard-neighbour substitution,
   each with a 2 % chance per reply, with the rest exactly as the model wrote it. It is output texture only — a URL, a
   path, an identifier-like run and an emoji sequence are never touched, and every edit moves whole code points, never
   bytes, so a Cyrillic letter is swapped whole or left alone. Only letters are edited, and a swap never moves a
   capital, so no word starts with a lowercase letter. `enabled` false answers the input unchanged and draws nothing;
   that is the one flag `brain.typos_enabled` sets. The rates are compile-time constants, not settings. */
class ReplyStyle {
public:
    ReplyStyle(bool enabled, typo_draw_fn draw)
        : enabled_(enabled),
          draw_(std::move(draw)) {}

    [[nodiscard]] std::string render(std::string_view reply) const;

private:
    bool enabled_;
    typo_draw_fn draw_;
};

} // namespace aw::smlq_sfw::brain

#endif // BRAIN_SRC_REPLY_STYLE_HPP
