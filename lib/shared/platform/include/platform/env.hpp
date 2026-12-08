/** @file env.hpp get_env / set_env / unset_env (the only environment access) */

#ifndef PLATFORM_ENV_HPP
#define PLATFORM_ENV_HPP

#include <optional>
#include <string>
#include <string_view>

namespace aw::smlq_sfw::platform {

/* The process environment, spelled once for each host: setenv/unsetenv on POSIX, _putenv_s on Windows (the CRT
 * has no setenv, and assigning the empty string is its documented way to remove a variable). */

/** Returns the value of `name`, or empty when it is not set. */
[[nodiscard]] std::optional<std::string> get_env(std::string_view name);

/** Sets `name` to `value`. Returns false when the host refused (an invalid name, out of memory). */
bool set_env(std::string_view name, std::string_view value);

/** Removes `name` from the environment. Returns false when the host refused. */
bool unset_env(std::string_view name);

} // namespace aw::smlq_sfw::platform

#endif // PLATFORM_ENV_HPP
