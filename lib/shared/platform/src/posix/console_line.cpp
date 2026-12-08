/** @file console_line.cpp The POSIX half of read_console_line: poll(2) in 100 ms slices bounds the wait on an
    interrupted prompt and read(2) takes a canonical line from stdin, so a stop request never blocks the prompt
    thread. */

#include "platform/console_line.hpp"

#include "platform/secret_string.hpp"

#include <cerrno>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>

#include <poll.h>
#include <unistd.h>

namespace aw::smlq_sfw::platform {

namespace {

/* The longest operator answer accepted: a credential beyond it is a paste accident, not a typed secret. */
constexpr std::size_t kMaxLine = 1024;

/* Wipes the accumulator on every exit, the early ones included: a stopped or failed prompt must not leave the bytes
 *  it already read behind. */
struct WipeOnExit {
    std::string& buffer;
    ~WipeOnExit() { wipe_string(buffer); }
};

} // namespace

/* poll() bounds how long the caller waits for an interrupted prompt, and canonical mode reports readability only
 * for a complete line, so a half-typed password never blocks. */
std::optional<SecretString> read_console_line(std::stop_token stop) {
    std::string line;
    const WipeOnExit wipe{line};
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
        /* One byte of headroom for the CR of a piped CRLF: it is not part of the credential and is stripped below. */
        if (line.size() > kMaxLine + 1) return std::nullopt;
    }
    if (!line.empty() && line.back() == '\r') line.pop_back(); /* piped CRLF input */
    if (line.size() > kMaxLine) return std::nullopt;
    return SecretString{std::move(line)};
}

} // namespace aw::smlq_sfw::platform
