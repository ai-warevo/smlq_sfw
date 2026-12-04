#include "platform/process.hpp"

namespace aw::smlq_sfw::platform {
int run_command(std::initializer_list<std::string_view> argv) noexcept {
    (void)argv;
    /* ponytail: never exercised on a real Windows desktop, so there is no unverified CreateProcess call
       here; add one when a test can drive it. Callers print their own fallback on a negative return. */
    return -1;
}

} // namespace aw::smlq_sfw::platform
