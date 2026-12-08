/** @file terminal_echo.cpp The Win32 half of ScopedEchoOff: a fail-closed no-op — the incomplete pimpl State is
    completed here for MSVC, and echo suppression on a real Windows console is still unimplemented. */

#include "platform/terminal_echo.hpp"

namespace aw::smlq_sfw::platform {

/* The header's pimpl needs a complete State in this TU: unique_ptr's default_delete is instantiated where
   the destructor is, and an incomplete type there fails to compile on MSVC (and is UB elsewhere). */
struct ScopedEchoOff::State {};

ScopedEchoOff::ScopedEchoOff(bool disable) noexcept {
    (void)disable;
    /* ponytail: no echo-off, so a Windows login echoes the password — SetConsoleMode once a console is exercised. */
}

ScopedEchoOff::~ScopedEchoOff() = default;

} // namespace aw::smlq_sfw::platform