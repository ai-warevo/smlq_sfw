#include "app/env.hpp"

#include <cstdlib>
#include <string>

namespace aw::smlq_sfw::app {

std::string get_env_or(const char* key, const char* fallback) {
    const char* val = std::getenv(key); // NOLINT(concurrency-mt-unsafe)
    return (val != nullptr) ? val : fallback;
}

} // namespace aw::smlq_sfw::app
