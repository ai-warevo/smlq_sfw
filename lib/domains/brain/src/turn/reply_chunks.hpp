/** @file reply_chunks.hpp reply_chunks, kReplyChunkMaxChars — the reply cut into the chat messages it is sent as */

#ifndef BRAIN_SRC_TURN_REPLY_CHUNKS_HPP
#define BRAIN_SRC_TURN_REPLY_CHUNKS_HPP

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace aw::smlq_sfw::brain {

/* The ceiling on one chat message, in characters as the reply's own caps count them: a code point, so a Cyrillic
   letter is one. It is far below the 4,096 units Telegram allows a message, so the channel's splitter stays the
   fallback and never the path. */
inline constexpr std::size_t kReplyChunkMaxChars = 1000;

/* The reply as the chat messages it is sent as, in order. A cut falls after a sentence terminator (`.`, `!`, `?`,
   `…`) that a blank or the end of the reply follows, and at a paragraph break — a blank line; a single line break
   inside a paragraph stays in the message. Each chunk keeps the terminator it ends on, and the blanks a cut falls in
   belong to neither side, so no chunk is empty or begins or ends with a blank. A sentence over the ceiling is cut at
   its last blank before the ceiling — never mid-word — and at the ceiling itself when a run has no blank. Joined,
   the chunks are the reply apart from those separator blanks. An empty or blank reply gives no chunk. Pure: nothing
   is injected and nothing is logged. */
[[nodiscard]] std::vector<std::string> reply_chunks(std::string_view reply);

} // namespace aw::smlq_sfw::brain

#endif // BRAIN_SRC_TURN_REPLY_CHUNKS_HPP
