#include "platform/console_line.hpp"

namespace aw::smlq_sfw::platform {

std::optional<std::string> read_console_line(std::stop_token stop) {
    (void)stop;
    /* ponytail: Windows is not built by CI (todo 055); "input unavailable" is the fail-closed path there. */
    return std::nullopt;
}

} // namespace aw::smlq_sfw::platform
