#include "platform/console_utf8.hpp"

#include <windows.h>

namespace aw::smlq_sfw::platform {

void enable_utf8_console() noexcept {
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
}

} // namespace aw::smlq_sfw::platform
