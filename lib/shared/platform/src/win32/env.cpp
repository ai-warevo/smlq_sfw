/** @file env.cpp The Win32 half of the only environment access: getenv_s sizes then copies the value and _putenv_s
    writes it (the empty string removes it), the CRT's secure API because bare getenv is C4996 under /W4. */

#include "platform/env.hpp"

#include <cstdlib>
#include <string>

namespace aw::smlq_sfw::platform {

/* getenv is C4996 under /W4, so the value is read with getenv_s: a first call with no buffer yields the size the
 * variable needs (0 when it is not set), a second copies it. _putenv_s is the one entry point to write: it sets a
 * variable, and setting it to the empty string removes it. */

std::optional<std::string> get_env(std::string_view name) {
    const std::string key(name);
    std::size_t needed = 0;
    if (::getenv_s(&needed, nullptr, 0, key.c_str()) != 0 || needed == 0) return std::nullopt;
    std::string value(needed, '\0');
    if (::getenv_s(&needed, value.data(), needed, key.c_str()) != 0) return std::nullopt;
    value.pop_back(); /* the terminating NUL */
    return value;
}

bool set_env(std::string_view name, std::string_view value) {
    const std::string key(name);
    const std::string val(value);
    return _putenv_s(key.c_str(), val.c_str()) == 0;
}

bool unset_env(std::string_view name) {
    const std::string key(name);
    return _putenv_s(key.c_str(), "") == 0;
}

} // namespace aw::smlq_sfw::platform
