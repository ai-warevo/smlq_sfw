/** @file file_watch.cpp The Win32 half of FileWatch: a fail-closed stub that reports no watch — ReadDirectoryChangesW
    with an overlapped read is still to come, and no test has watched a real Windows directory. */

#include "platform/file_watch.hpp"

#include <chrono>
#include <system_error>
#include <utility>
#include <vector>

namespace aw::smlq_sfw::platform {

std::expected<FileWatch, std::error_code> watch_file(const std::filesystem::path& path) {
    (void)path;
    /* ponytail: no Win32 watch, so a reload runs nowhere on Windows — ReadDirectoryChangesW on the parent directory with an overlapped read, filtered to the name. */
    return std::unexpected(std::make_error_code(std::errc::not_supported));
}

/* No watch is ever built on this half, so these are the shape the linker needs rather than code with a state to
   reach: the descriptor stays -1 and the destructor has nothing to close. */
FileWatch::FileWatch(FileWatch&& other) noexcept = default;
FileWatch& FileWatch::operator=(FileWatch&& other) noexcept = default;
FileWatch::~FileWatch() = default;

std::vector<FileEvent> FileWatch::poll(std::chrono::milliseconds timeout) {
    (void)timeout;
    return {FileEvent::broken};
}

} // namespace aw::smlq_sfw::platform
