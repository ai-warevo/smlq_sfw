/** @file console_utf8.cpp The Win32 half of enable_utf8_console: SetConsoleOutputCP and SetConsoleCP to CP_UTF8,
    so a non-ASCII login credential survives the console code page. */

#include "platform/console_utf8.hpp"

#include <windows.h>

namespace aw::smlq_sfw::platform {

void enable_utf8_console() noexcept {
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
}

} // namespace aw::smlq_sfw::platform
