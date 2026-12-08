/** @file outbound_text.cpp Telegram's 4096-unit limit and the code-point-safe split */

#include "outbound/outbound_text.hpp"

namespace aw::smlq_sfw::channel_tg {

std::vector<std::string> split_message_text(std::string_view text) {
    std::vector<std::string> parts;
    const auto* bytes = text.data();
    std::size_t begin = 0;
    std::size_t length = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const auto byte = static_cast<unsigned char>(bytes[i]);
        if ((byte & 0xC0) == 0x80) continue; /* a continuation byte belongs to the code point before it */
        const std::size_t units = (byte & 0xF8) == 0xF0 ? 2 : 1; /* astral: a surrogate pair in UTF-16 */
        if (length + units > kMaxMessageTextLength) {
            parts.emplace_back(text.substr(begin, i - begin));
            begin = i;
            length = 0;
        }
        length += units;
    }
    parts.emplace_back(text.substr(begin));
    return parts;
}

} // namespace aw::smlq_sfw::channel_tg
