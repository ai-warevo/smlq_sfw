#include "platform/process.hpp"

#include <cerrno>
#include <cstdlib>
#include <string>
#include <vector>

#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

namespace aw::smlq_sfw::platform {

int run_command(std::initializer_list<std::string_view> argv) noexcept {
    if (argv.size() == 0) return -1;

    /* posix_spawnp takes a char* array, so each view becomes an owned, null-terminated copy that outlives the
     * call: no const_cast on the caller's buffer. It resolves argv[0] through PATH exactly as a shell would,
     * without a shell. */
    std::vector<std::string> owned{argv.begin(), argv.end()};
    std::vector<char*> args;
    args.reserve(owned.size() + 1);
    for (auto& arg : owned)
        args.push_back(arg.data());
    args.push_back(nullptr);

    pid_t pid = 0;
    if (posix_spawnp(&pid, args.front(), nullptr, nullptr, args.data(), environ) != 0) return -1;

    int status = 0;
    if (waitpid(pid, &status, 0) != pid || !WIFEXITED(status)) return -1;
    return WEXITSTATUS(status);
}

} // namespace aw::smlq_sfw::platform
