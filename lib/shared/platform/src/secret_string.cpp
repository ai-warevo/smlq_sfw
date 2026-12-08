/** @file secret_string.cpp wipe_string: the one definition of the string wipe, out of line because its callers
    pass a string a move just emptied on purpose — an inlined body would read that deliberate wipe as a use after
    move, and two statements gain nothing from expansion in every translation unit. */

#include "platform/secret_string.hpp"

namespace aw::smlq_sfw::platform {

void wipe_string(std::string& value) noexcept {
    wipe_memory(value.data(), value.capacity());
    value.clear();
}

} // namespace aw::smlq_sfw::platform
