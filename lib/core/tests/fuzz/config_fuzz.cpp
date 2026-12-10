/** @file config_fuzz.cpp libFuzzer over the config JSON parser: the text only, no file and no network */

#include "core/config.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace core = aw::smlq_sfw::core;

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    const std::string_view text{reinterpret_cast<const char*>(data), size};
    (void)core::parse_config(text);
    return 0;
}
