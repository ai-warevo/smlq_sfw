/** @file wipe_memory.cpp The Win32 half of wipe_memory: SecureZeroMemory, which the UCRT documents as never
    optimised away — unlike a memset of a buffer the compiler can see is dead. */

#include "platform/wipe_memory.hpp"

#include <windows.h>

namespace aw::smlq_sfw::platform {

void wipe_memory(void* data, std::size_t size) noexcept {
    if (data == nullptr || size == 0) return;
    ::SecureZeroMemory(data, size);
}

} // namespace aw::smlq_sfw::platform
