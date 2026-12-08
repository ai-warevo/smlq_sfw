/** @file terminal_echo.cpp The Win32 half of ScopedEchoOff: a fail-closed no-op — the incomplete pimpl State is
    completed here for MSVC, and echo suppression on a real Windows console is still unimplemented. */

#include "platform/terminal_echo.hpp"

namespace aw::smlq_sfw::platform {

/* The header's pimpl needs a complete State in this TU: unique_ptr's default_delete is instantiated where
   the destructor is, and an incomplete type there fails to compile on MSVC (and is UB elsewhere). */
struct ScopedEchoOff::State {};

ScopedEchoOff::ScopedEchoOff(bool disable) noexcept {
    (void)disable;
    /* ponytail: echo suppression is not implemented here — never exercised on a real Windows console. The
       password prompt relies on the caller's decision to treat a missing console as fail-closed. */
}

ScopedEchoOff::~ScopedEchoOff() = default;

} // namespace aw::smlq_sfw::platform