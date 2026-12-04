#include "platform/console_line.hpp"

namespace aw::smlq_sfw::platform {

std::optional<std::string> read_console_line(std::stop_token stop) {
    (void)stop;
    /* ponytail: never exercised on a real Windows console (CI builds and tests it, but no test types into
       one); "input unavailable" is the fail-closed path there. Implement with ReadConsoleW when needed. */
    return std::nullopt;
}

} // namespace aw::smlq_sfw::platform
