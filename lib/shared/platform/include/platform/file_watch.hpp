/** @file file_watch.hpp FileWatch / watch_file (the changes to one file, reported on the caller's schedule) */

#ifndef PLATFORM_FILE_WATCH_HPP
#define PLATFORM_FILE_WATCH_HPP

#include <chrono>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <system_error>
#include <utility>
#include <vector>

namespace aw::smlq_sfw::platform {

/* What happened to the watched name since the previous poll(). One entry per event the host queued, in the order it
   queued them; the caller decides what each means. */
enum class FileEvent : std::uint8_t {
    /* The file changed: it was created, written, renamed over the watched name, or taken away from it. The caller
       re-reads and decides whether the new file is one it accepts. */
    changed,
    /* The watch is broken: the host's event queue overflowed, so events were lost, or the watched directory was
       removed, moved or unmounted, so nothing more will be reported for it. The caller re-reads from scratch and,
       if it still needs to see changes, makes a new watch — a broken one stays quiet. */
    broken,
};

/** Watches one file's name for changes. The directory holding it is what the OS watches, filtered down to this name,
 *  so a rename or an atomic replace of the file (an editor's temporary renamed over the target) is reported rather
 *  than ending the watch: the watch survives the new inode. It reports and nothing else — what a change means is the
 *  caller's policy, and `platform` never logs.
 *
 *  Construct one with watch_file(); a moved-from watch watches nothing. Not thread-safe: one thread polls it, the
 *  schedule (debounce, stop check) is that thread's. */
class FileWatch {
public:
    FileWatch(FileWatch&& other) noexcept;
    FileWatch& operator=(FileWatch&& other) noexcept;
    FileWatch(const FileWatch&) = delete;
    FileWatch& operator=(const FileWatch&) = delete;
    ~FileWatch();

    /** The events queued since the previous call — empty when the file was untouched — waiting at most `timeout` for
     *  the first one. A zero timeout answers what is already queued, without waiting. A wait a signal interrupts
     *  reports nothing, so a caller watching its stop token is never held here; a read the OS refuses reports
     *  `broken`, since the watch can no longer vouch for what happened, and so does a moved-from watch, which has
     *  nothing left to poll. */
    [[nodiscard]] std::vector<FileEvent> poll(std::chrono::milliseconds timeout);

private:
    friend std::expected<FileWatch, std::error_code> watch_file(const std::filesystem::path& path);

    /* The POSIX half's inotify descriptor, which the destructor closes. The Win32 half is a fail-closed stub and
       never builds a watch, so there it stays -1 — one object, two hosts, the trio's usual shape. */
    int fd_ = -1;
    /* The file name the directory's events are filtered down to. A name rather than a descriptor because an atomic
       replace swaps the inode under a watch that named the file's old one. */
    std::filesystem::path name_;

    FileWatch(int fd, std::filesystem::path name) noexcept
        : fd_(fd),
          name_(std::move(name)) {}
};

/** Watches `path`'s name — which need not exist yet, so a configuration file can be created under the watch — and
 *  reports an error when the host cannot watch its directory or when the path names no file at all. */
[[nodiscard]] std::expected<FileWatch, std::error_code> watch_file(const std::filesystem::path& path);

} // namespace aw::smlq_sfw::platform

#endif // PLATFORM_FILE_WATCH_HPP
