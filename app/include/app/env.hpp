#ifndef APP_ENV_HPP
#define APP_ENV_HPP

#include <string>

namespace aw::smlq_sfw::app {

/* Returns the env var value, or `fallback` when unset. */
std::string get_env_or(const char* key, const char* fallback);

} // namespace aw::smlq_sfw::app

#endif // APP_ENV_HPP
