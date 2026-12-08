/** @file fd_stream.cpp The POSIX half of CaptureStream: dup saves the C stream's descriptor, dup2 points it at the
    temporary file for the object's lifetime, and the destructor restores and flushes. */

#include "platform/fd_stream.hpp"

#include <fcntl.h>
#include <unistd.h>

#include <cstdio>
#include <fstream>
#include <utility>

namespace aw::smlq_sfw::platform {

CaptureStream::CaptureStream(std::FILE* stream, std::filesystem::path file)
    : stream_(stream),
      file_(std::move(file)) {
    /* open() is variadic by POSIX definition; there is no non-vararg fd open to call instead. */
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
    const int fd = ::open(file_.c_str(), O_WRONLY | O_CREAT | O_TRUNC, S_IRUSR | S_IWUSR);
    if (fd < 0) return;
    const int target = ::fileno(stream_);
    saved_fd_ = ::dup(target);
    if (saved_fd_ < 0) {
        ::close(fd);
        return;
    }
    if (::dup2(fd, target) < 0) {
        ::close(saved_fd_);
        saved_fd_ = -1;
        ::close(fd);
        return;
    }
    ::close(fd);
}

CaptureStream::~CaptureStream() {
    if (saved_fd_ < 0) return;
    /* A failed flush leaves the file short; a destructor has nowhere to say so, and the caller's assertion on
       the content is where it shows. */
    static_cast<void>(std::fflush(stream_));
    ::dup2(saved_fd_, ::fileno(stream_));
    ::close(saved_fd_);
    std::filesystem::remove(file_);
}

std::string CaptureStream::contents() const {
    /* Same discard as in the destructor: what reached the file is what the caller gets to see. */
    static_cast<void>(std::fflush(stream_));
    std::ifstream in(file_);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

} // namespace aw::smlq_sfw::platform
