/** @file console_line.hpp read_console_line (stop-aware secret line from stdin) */

#ifndef PLATFORM_CONSOLE_LINE_HPP
#define PLATFORM_CONSOLE_LINE_HPP

#include "platform/secret_string.hpp"

#include <optional>
#include <stop_token>

namespace aw::smlq_sfw::platform {

/** Reads one line from standard input without echoing anything itself, and returns it as the secret it is: the
 *  caller owns the container, whose destructor wipes the bytes. Returns std::nullopt when `stop` is requested
 *  (checked at least every 100 ms, so a prompt never blocks shutdown), at end of input, when no console is available,
 *  or when the line is longer than 1 KiB — a credential that long is a paste accident, and the caller already reads
 *  std::nullopt as "no console". The trailing newline and a piped carriage return are stripped. */
[[nodiscard]] std::optional<SecretString> read_console_line(std::stop_token stop);

} // namespace aw::smlq_sfw::platform

#endif // PLATFORM_CONSOLE_LINE_HPP
