/** @file wipe_memory.cpp The POSIX half of wipe_memory: explicit_bzero, whose writes the C library makes
    observable to the optimizer precisely so a dying buffer's contents cannot be dropped as dead stores. */

#include "platform/wipe_memory.hpp"

#include <cstring>

namespace aw::smlq_sfw::platform {

void wipe_memory(void* data, std::size_t size) noexcept {
    if (data == nullptr || size == 0) return;
    ::explicit_bzero(data, size);
}

} // namespace aw::smlq_sfw::platform
