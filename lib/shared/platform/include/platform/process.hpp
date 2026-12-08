/** @file process.hpp run_command (argument vector, PATH lookup, never a shell) */

#ifndef PLATFORM_PROCESS_HPP
#define PLATFORM_PROCESS_HPP

#include <initializer_list>
#include <string_view>

namespace aw::smlq_sfw::platform {

/** Runs `argv.begin()[0]` with the rest as its argument vector, resolving the program through PATH, inheriting this
 *  process's stdio and waiting for it. Never goes through a shell, so the arguments need no quoting.
 *  Returns the exit code, or a negative value when the program could not be started, waited for or exited
 *  normally (killed by a signal). An empty `argv` is rejected with a negative value. */
[[nodiscard]] int run_command(std::initializer_list<std::string_view> argv) noexcept;

} // namespace aw::smlq_sfw::platform

#endif // PLATFORM_PROCESS_HPP
