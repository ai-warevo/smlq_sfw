/** @file process.cpp The POSIX half of run_command: posix_spawnp resolves a bare program through PATH with the
    argument vector unchanged — never a shell — and waitpid reports the child's exit status. */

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
    try {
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

        /* A signal delivered to this thread while waitpid blocks leaves it with EINTR — the installed handlers
         * do not set SA_RESTART — and the child is still ours to reap. Any other failure is a failure. */
        int status = 0;
        pid_t waited = waitpid(pid, &status, 0);
        while (waited < 0 && errno == EINTR)
            waited = waitpid(pid, &status, 0);
        if (waited != pid || !WIFEXITED(status)) return -1;
        return WEXITSTATUS(status);
    } catch (...) {
        /* Building the argument vectors allocates. The contract is a negative exit code and noexcept, so an
           allocation failure is reported as -1 rather than terminating the process; the caller logs the failure. */
        return -1;
    }
}

} // namespace aw::smlq_sfw::platform
