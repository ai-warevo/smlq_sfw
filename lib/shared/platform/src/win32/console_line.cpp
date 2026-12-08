/** @file console_line.cpp The Win32 half of read_console_line: a fail-closed stub that reports no console —
    ReadConsoleW with the stop token is still to come, and no test has ever typed into a real Windows console. */

#include "platform/console_line.hpp"

#include "platform/secret_string.hpp"

#include <optional>

namespace aw::smlq_sfw::platform {

std::optional<SecretString> read_console_line(std::stop_token stop) {
    (void)stop;
    /* ponytail: never exercised on a real Windows console, so input never arrives — implement with ReadConsoleW. */
    return std::nullopt;
}

} // namespace aw::smlq_sfw::platform
