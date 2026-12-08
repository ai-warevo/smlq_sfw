/** @file console_utf8.cpp The POSIX half of enable_utf8_console: a no-op, because a POSIX terminal inherits UTF-8
    from the environment and has no console code page to switch. */

#include "platform/console_utf8.hpp"

namespace aw::smlq_sfw::platform {

/* POSIX terminals inherit UTF-8 from the environment; there is no console code page to switch. */
void enable_utf8_console() noexcept {}

} // namespace aw::smlq_sfw::platform
