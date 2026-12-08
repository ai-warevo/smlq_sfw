/** @file fd_stream.hpp CaptureStream (a C stream redirected into a file for a scope) */

#ifndef PLATFORM_FD_STREAM_HPP
#define PLATFORM_FD_STREAM_HPP

#include <cstdio>
#include <filesystem>
#include <string>

namespace aw::smlq_sfw::platform {

/** Redirects a C standard stream (`stdout` or `stderr`, by the FILE*) into a temporary file for the object's
 *  lifetime and restores the previous descriptor on destruction, so everything written through the stream while
 *  the object lives is read back with contents(). The swap is on the descriptor, not the FILE*: fmt::print and
 *  the C stdio buffers write through the fd underneath, so the application's own output is captured untouched
 *  while Catch2's console keeps working. A null stream, a failed open or a failed dup leaves the stream alone and
 *  valid() false, and contents() then reads nothing. The destructor's restore is a best effort — it has nowhere
 *  to report a failure, so a stream whose descriptor went away keeps pointing at the file, which stays behind.
 *  Not reentrant: one capture per stream at a time. */
class CaptureStream {
public:
    /* `stream` is stdout or stderr; `file` is created or truncated. */
    CaptureStream(std::FILE* stream, std::filesystem::path file);
    ~CaptureStream();
    CaptureStream(const CaptureStream&) = delete;
    CaptureStream& operator=(const CaptureStream&) = delete;

    /* True when the redirection is in place. */
    [[nodiscard]] bool valid() const noexcept { return saved_fd_ >= 0; }

    /* What the stream has written so far: the C buffer is flushed to the descriptor before reading, so a
     * caller sees its own output without a race against the file. */
    [[nodiscard]] std::string contents() const;

private:
    std::FILE* stream_ = nullptr;
    std::filesystem::path file_;
    int saved_fd_ = -1;
};

} // namespace aw::smlq_sfw::platform

#endif // PLATFORM_FD_STREAM_HPP
