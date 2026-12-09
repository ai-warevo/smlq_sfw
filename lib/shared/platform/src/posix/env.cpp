/** @file env.cpp The POSIX half of the only environment access: getenv/setenv/unsetenv, with a NUL-terminated copy
    of the name; none of the three is thread-safe, so only the start-up read and the tests call them. */

#include "platform/env.hpp"

#include <cstdlib>

namespace aw::smlq_sfw::platform {

/* setenv() and unsetenv() take a NUL-terminated name; the string_view is copied for the call. */

/* The three are process-global and POSIX makes none of them thread-safe. The one production read (SMLQ_CONFIG_PATH,
   in load_config) runs in app::run() before the first thread exists, and the two mutators exist for the tests
   (app/tests/test_env.hpp), which call them from one thread: a running bot never touches the environment, its
   settings are in the config file. */
// NOLINTBEGIN(concurrency-mt-unsafe)
std::optional<std::string> get_env(std::string_view name) {
    const std::string key(name);
    const char* value = std::getenv(key.c_str());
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
// NOLINTEND(concurrency-mt-unsafe)

} // namespace aw::smlq_sfw::platform
