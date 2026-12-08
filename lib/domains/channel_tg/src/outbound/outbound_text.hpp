/** @file outbound_text.hpp Telegram's 4096-unit limit and the code-point-safe split */

/* Private to channel_tg. The guard is hand-written: llvm-header-guard derives guards from include/ paths, which a
   header outside include/ does not have. */
#ifndef CHANNEL_TG_SRC_OUTBOUND_TEXT_HPP
#define CHANNEL_TG_SRC_OUTBOUND_TEXT_HPP

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace aw::smlq_sfw::channel_tg {

/* Telegram's per-message text limit: TDLib's message_text_length_max option. */
constexpr std::size_t kMaxMessageTextLength = 4096;

/* Cuts text into consecutive parts of at most kMaxMessageTextLength characters, never inside a code point. Telegram
   counts UTF-16 code units (its entity offsets are in them), so that is what is counted here: the same as code
   points for everything but emoji and other astral characters, and where the two differ this cuts earlier, never
   later. Text within the limit is one part. */
std::vector<std::string> split_message_text(std::string_view text);

} // namespace aw::smlq_sfw::channel_tg

#endif // CHANNEL_TG_SRC_OUTBOUND_TEXT_HPP
