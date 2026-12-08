/** @file console_line.hpp read_console_line (stop-aware line from stdin) */

#ifndef PLATFORM_CONSOLE_LINE_HPP
#define PLATFORM_CONSOLE_LINE_HPP

#include <optional>
#include <stop_token>
#include <string>

namespace aw::smlq_sfw::platform {

/** Reads one line from standard input without echoing anything itself. Returns std::nullopt when `stop` is
 *  requested (checked at least every 100 ms, so a prompt never blocks shutdown), at end of input, or when no
 *  console is available. The trailing newline and a piped carriage return are stripped. */
[[nodiscard]] std::optional<std::string> read_console_line(std::stop_token stop);

} // namespace aw::smlq_sfw::platform

#endif // PLATFORM_CONSOLE_LINE_HPP
