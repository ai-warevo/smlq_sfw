#include "platform/terminal_echo.hpp"

namespace aw::smlq_sfw::platform {

ScopedEchoOff::ScopedEchoOff(bool disable) noexcept {
    (void)disable;
    /* ponytail: Windows is not built by CI (todo 055); the password prompt there relies on the caller's
       decision to treat a missing console as fail-closed, not on echo suppression. */
}

ScopedEchoOff::~ScopedEchoOff() = default;

} // namespace aw::smlq_sfw::platform