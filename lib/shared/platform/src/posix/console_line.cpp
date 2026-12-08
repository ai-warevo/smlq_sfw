/** @file console_line.cpp The POSIX half of read_console_line: poll(2) in 100 ms slices bounds the wait on an
    interrupted prompt and read(2) takes a canonical line from stdin, so a stop request never blocks the prompt
    thread. */

#include "platform/console_line.hpp"

#include <cerrno>
#include <optional>
#include <string>

#include <poll.h>
#include <unistd.h>

namespace aw::smlq_sfw::platform {

/* poll() bounds how long the caller waits for an interrupted prompt, and canonical mode reports readability only
 * for a complete line, so a half-typed password never blocks. */
std::optional<std::string> read_console_line(std::stop_token stop) {
    std::string line;
    for (;;) {
        if (stop.stop_requested()) return std::nullopt;
        struct pollfd pfd{};
        pfd.fd = STDIN_FILENO;
        pfd.events = POLLIN;
        const int rc = poll(&pfd, 1, 100);
        if (rc < 0) {
            if (errno == EINTR) continue;
            return std::nullopt;
        }
        if (rc == 0) continue;
        char c = '\0';
        if (::read(STDIN_FILENO, &c, 1) <= 0) return std::nullopt; /* EOF or bad fd: nobody is at the console */
        if (c == '\n') break;
        line.push_back(c);
    }
    if (!line.empty() && line.back() == '\r') line.pop_back(); /* piped CRLF input */
    return line;
}

} // namespace aw::smlq_sfw::platform
