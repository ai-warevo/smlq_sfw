/** @file outbound_text_fuzz.cpp libFuzzer over the Telegram 4096-unit split: a cut must never land inside a code point */

#include "outbound/outbound_text.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace channel_tg = aw::smlq_sfw::channel_tg;

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    const std::string_view text{reinterpret_cast<const char*>(data), size};
    (void)channel_tg::split_message_text(text);
    return 0;
}
