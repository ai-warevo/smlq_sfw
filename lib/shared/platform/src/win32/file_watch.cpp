/** @file file_watch.cpp The Win32 half of FileWatch: the file's own size and last-write time polled on the caller's
    schedule. It reports the events the POSIX half's inotify queue does — the watched name changed, and the watch went
    away with its directory — one per transition it saw, since there is no queue to drain. */

#include "platform/file_watch.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace aw::smlq_sfw::platform {

namespace {

/* How long one poll sleeps before it looks again: short enough that a change is seen within a slice of the caller's
   wait — the reload's half-second bound — and long enough that a watch waiting out a quiet window costs a few stats a
   second rather than a spin. */
constexpr std::chrono::milliseconds kPollSlice{50};

/* ponytail: polling sees a change up to one slice late and misses a rewrite that leaves the size and the write time unchanged — ReadDirectoryChangesW with an overlapped read is the event-exact form. */

/* The name's state as one look sees it. `exists` false is "not there", which is not an error: the caller may be
   watching for the file to appear. */
struct Stamp {
    bool exists = false;
    std::uintmax_t size = 0;
    std::filesystem::file_time_type write_time{};
};

/* An empty parent names the current directory, which is what a bare "config.json" means. */
std::filesystem::path parent_of(const std::filesystem::path& path) {
    const auto parent = path.parent_path();
    return parent.empty() ? std::filesystem::path{"."} : parent;
}

std::expected<Stamp, std::error_code> look(const std::filesystem::path& path) {
    std::error_code error;
    const auto status = std::filesystem::status(path, error);
    /* checked before `error`: a status that is not_found is an answer, not a failure, on every host. */
    if (status.type() == std::filesystem::file_type::not_found) return Stamp{};
    if (error) return std::unexpected(error);
    const auto write_time = std::filesystem::last_write_time(path, error);
    if (error) return std::unexpected(error);
    const auto size = std::filesystem::file_size(path, error);
    if (error) return std::unexpected(error);
    return Stamp{true, size, write_time};
}

} // namespace

/* Nothing here holds a descriptor or a thread: the path and the baseline are the whole state, so the moves and the
   destructor are the class's defaults. */
FileWatch::FileWatch(FileWatch&& other) noexcept = default;
FileWatch& FileWatch::operator=(FileWatch&& other) noexcept = default;
FileWatch::~FileWatch() = default;

std::vector<FileEvent> FileWatch::poll(std::chrono::milliseconds timeout) {
    /* A moved-from watch has nothing left to poll: the honest answer is the broken event, not silence. */
    if (path_.empty()) return {FileEvent::broken};

    const auto deadline = std::chrono::steady_clock::now() + std::max(timeout, std::chrono::milliseconds::zero());
    for (;;) {
        /* The directory the name lives in is what the watch could report on: gone, nothing more arrives for the name,
           which is the broken event the caller rebuilds on — the same answer the POSIX half gives when the directory
           it watched is removed. */
        std::error_code error;
        if (!std::filesystem::is_directory(parent_of(path_), error)) return {FileEvent::broken};

        const auto current = look(path_);
        if (!current) return {FileEvent::broken};
        if (current->exists != exists_ || current->size != size_ || current->write_time != write_time_) {
            exists_ = current->exists;
            size_ = current->size;
            write_time_ = current->write_time;
            return {FileEvent::changed};
        }
        const auto remaining =
            std::chrono::ceil<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now());
        if (remaining <= std::chrono::milliseconds::zero()) return {};
        std::this_thread::sleep_for(std::min(kPollSlice, remaining));
    }
}

std::expected<FileWatch, std::error_code> watch_file(const std::filesystem::path& path) {
    const auto name = path.filename();
    /* A path that names no file — a directory, a trailing separator — is nothing to watch. */
    if (name.empty()) return std::unexpected(std::make_error_code(std::errc::invalid_argument));

    /* The name is watched only inside a directory that is there, as the POSIX half's inotify requires: a watch under a
       directory that is not is one the caller has to make again rather than one that reports. The file itself need
       not exist, which is how a configuration file can appear under the watched name. */
    std::error_code error;
    if (!std::filesystem::is_directory(parent_of(path), error)) {
        return std::unexpected(error ? error : std::make_error_code(std::errc::no_such_file_or_directory));
    }

    const auto stamp = look(path);
    if (!stamp) return std::unexpected(stamp.error());

    FileWatch watch{-1, name};
    watch.path_ = path;
    watch.exists_ = stamp->exists;
    watch.size_ = stamp->size;
    watch.write_time_ = stamp->write_time;
    return watch;
}

} // namespace aw::smlq_sfw::platform
