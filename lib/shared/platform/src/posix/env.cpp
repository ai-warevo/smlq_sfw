#include "platform/env.hpp"

#include <cstdlib>

namespace aw::smlq_sfw::platform {

/* setenv() and unsetenv() take a NUL-terminated name; the string_view is copied for the call. */

std::optional<std::string> get_env(std::string_view name) {
    const std::string key(name);
    const char* value = std::getenv(key.c_str()); // NOLINT(concurrency-mt-unsafe)
    if (value == nullptr) return std::nullopt;
    return std::string(value);
}

bool set_env(std::string_view name, std::string_view value) {
    const std::string key(name);
    const std::string val(value);
    return ::setenv(key.c_str(), val.c_str(), 1) == 0;
}

bool unset_env(std::string_view name) {
    const std::string key(name);
    return ::unsetenv(key.c_str()) == 0;
}

} // namespace aw::smlq_sfw::platform
