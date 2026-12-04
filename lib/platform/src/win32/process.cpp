#include "platform/process.hpp"

namespace aw::smlq_sfw::platform {
int run_command(std::initializer_list<std::string_view> argv) noexcept {
    (void)argv;
    /* ponytail: Windows is not built by CI (todo 055), so there is no unverified CreateProcess call here; add
       one once that platform is a tested target. Callers print their own fallback on a negative return. */
    return -1;
}

} // namespace aw::smlq_sfw::platform
