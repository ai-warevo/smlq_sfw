/** @file wipe_memory.hpp wipe_memory (the zero-overwrite whose stores the optimizer may not elide) */

#ifndef PLATFORM_WIPE_MEMORY_HPP
#define PLATFORM_WIPE_MEMORY_HPP

#include <cstddef>

namespace aw::smlq_sfw::platform {

/** Overwrites the `size` bytes at `data` with zeros, and the writes cannot be elided: a plain loop or `std::fill`
 *  over a buffer that is about to be freed is a dead store, and dropping it is exactly the copy a wipe exists to
 *  remove. The guarantee is the host's (`explicit_bzero` on POSIX, `SecureZeroMemory` on Win32), which is why this
 *  is a trio and not an inline loop.
 *
 *  A null `data` or a zero `size` is a no-op, so an empty secret needs no guard at the call site. */
void wipe_memory(void* data, std::size_t size) noexcept;

} // namespace aw::smlq_sfw::platform

#endif // PLATFORM_WIPE_MEMORY_HPP
