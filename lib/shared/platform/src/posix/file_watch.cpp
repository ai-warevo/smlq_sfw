/** @file file_watch.cpp The POSIX half of FileWatch: inotify watches the file's directory and its events are filtered
    down to the watched name, so a rename or an atomic replace over the target is reported instead of ending the
    watch. The descriptor is non-blocking and close-on-exec, and poll() bounds every wait. */

#include "platform/file_watch.hpp"

#include <array>
#include <cerrno>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <system_error>
#include <utility>
#include <vector>

#include <poll.h>
#include <sys/inotify.h>
#include <unistd.h>

namespace aw::smlq_sfw::platform {

namespace {

/* One read() fills this: a run of inotify_event records, each with its own padded name. */
constexpr std::size_t kBufferSize = 4096;

/* What the directory is watched for: a write in place, a name appearing (the file created, or an editor's temporary
   renamed over it), a name going away, and the directory itself moving or going away. IN_ONLYDIR makes the watch
   itself the check that the parent is a directory. */
constexpr std::uint32_t kMask = IN_MODIFY | IN_CLOSE_WRITE | IN_CREATE | IN_MOVED_TO | IN_MOVED_FROM | IN_DELETE |
                                IN_DELETE_SELF | IN_MOVE_SELF | IN_ONLYDIR;

std::error_code last_error() {
    return {errno, std::generic_category()};
}

/* The poll(2) timeout as the int it takes: a negative value there means "wait forever", so a negative bound clamps to
   zero and a bound longer than the int clamps to its maximum. */
int poll_timeout(std::chrono::milliseconds timeout) {
    const auto count = timeout.count();
    constexpr auto kMax = std::numeric_limits<int>::max();
    if (count <= 0) return 0;
    return count >= kMax ? kMax : static_cast<int>(count);
}

/* True when the record says the watched directory is gone or unusable — the one outcome a re-read cannot settle,
   because nothing more will be reported for it. */
bool ends_the_watch(const inotify_event& event) {
    return (event.mask & (IN_DELETE_SELF | IN_MOVE_SELF | IN_IGNORED | IN_UNMOUNT)) != 0U;
}

} // namespace

FileWatch::FileWatch(FileWatch&& other) noexcept
    : fd_(std::exchange(other.fd_, -1)),
      name_(std::move(other.name_)) {}

FileWatch& FileWatch::operator=(FileWatch&& other) noexcept {
    if (this == &other) return *this;
    /* The descriptor this watch held goes first: a move that left it open would leak it on every reassignment. */
    if (fd_ >= 0) static_cast<void>(::close(fd_));
    fd_ = std::exchange(other.fd_, -1);
    name_ = std::move(other.name_);
    return *this;
}

FileWatch::~FileWatch() {
    if (fd_ >= 0) static_cast<void>(::close(fd_));
}

std::vector<FileEvent> FileWatch::poll(std::chrono::milliseconds timeout) {
    std::vector<FileEvent> events;
    /* A moved-from watch (or the Win32 stub's shape) has no descriptor to ask: the honest answer is that it watches
       nothing, which is the broken event, not silence. */
    if (fd_ < 0) return {FileEvent::broken};

    struct pollfd descriptor{};
    descriptor.fd = fd_;
    descriptor.events = POLLIN;
    const int ready = ::poll(&descriptor, 1, poll_timeout(timeout));
    if (ready < 0) {
        /* A signal interrupted the wait: nothing was queued for this call, and the caller checks its stop token
           next — reporting no events keeps that check on time instead of turning a signal into a failure. */
        if (errno == EINTR) return events;
        return {FileEvent::broken};
    }
    if (ready == 0) return events; /* the timeout: the file was untouched */

    /* The descriptor is non-blocking, so this drains what the queue holds and stops at EAGAIN instead of waiting for
       an event that may be a minute away — a full buffer is read again rather than left for the next call. */
    for (;;) {
        alignas(inotify_event) std::array<char, kBufferSize> buffer{};
        const ssize_t got = ::read(fd_, buffer.data(), buffer.size());
        if (got < 0) {
            if (errno == EINTR) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) break; /* drained */
            events.push_back(FileEvent::broken);
            break;
        }
        if (got == 0) break;

        const auto size = static_cast<std::size_t>(got);
        std::size_t offset = 0;
        while (offset + sizeof(inotify_event) <= size) {
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast) — inotify packs its records into the bytes it fills
            const auto* event = reinterpret_cast<const inotify_event*>(buffer.data() + offset);
            /* The record's own length field decides the next offset: the name is padded, so it is not strlen. */
            const std::size_t record = sizeof(inotify_event) + event->len;
            if (offset + record > size) {
                /* The kernel hands back whole records, so this cannot happen; if it did, every later byte is
                   untrustworthy too. */
                events.push_back(FileEvent::broken);
                return events;
            }
            offset += record;

            /* The record's name is a flexible array at its tail, so the pointer to it is spelled out; len > 0 says a
               name is there, and the padding after it is not part of the comparison. */
            const bool named = event->len > 0 && name_.native() == static_cast<const char*>(event->name);
            if ((event->mask & IN_Q_OVERFLOW) != 0U || ends_the_watch(*event)) {
                events.push_back(FileEvent::broken);
            } else if (named) {
                events.push_back(FileEvent::changed);
            }
        }
    }
    return events;
}

std::expected<FileWatch, std::error_code> watch_file(const std::filesystem::path& path) {
    auto name = path.filename();
    /* A path that names no file — a directory, a trailing separator — is nothing to watch, and an empty name would
       match the directory's own events. */
    if (name.empty()) return std::unexpected(std::make_error_code(std::errc::invalid_argument));

    /* The directory is watched, never the file: an atomic replace swaps the inode, so a watch on the old one would
       be dead by the time the editor's rename finished. IN_CLOEXEC keeps the descriptor out of the children
       platform::run_command spawns. */
    const std::filesystem::path directory =
        path.parent_path().empty() ? std::filesystem::path{"."} : path.parent_path();
    const int fd = ::inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (fd < 0) return std::unexpected(last_error());
    if (::inotify_add_watch(fd, directory.c_str(), kMask) < 0) {
        const std::error_code error = last_error();
        static_cast<void>(::close(fd));
        return std::unexpected(error);
    }
    return FileWatch{fd, std::move(name)};
}

} // namespace aw::smlq_sfw::platform
