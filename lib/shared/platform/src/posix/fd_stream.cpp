/** @file fd_stream.cpp The POSIX half of CaptureStream: dup saves the C stream's descriptor, dup2 points it at the
    temporary file for the object's lifetime, and the destructor restores and flushes. */

#include "platform/fd_stream.hpp"

#include <fcntl.h>
#include <unistd.h>

#include <cstdio>
#include <fstream>
#include <system_error>
#include <utility>

namespace aw::smlq_sfw::platform {

CaptureStream::CaptureStream(std::FILE* stream, std::filesystem::path file)
    : stream_(stream),
      file_(std::move(file)) {
    /* A null stream has no descriptor to redirect: the object stays inert and valid() reports it. */
    if (stream_ == nullptr) return;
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
    if (!valid()) return;
    /* A failed flush leaves the file short; a destructor has nowhere to say so, and the caller's assertion on
       the content is where it shows. */
    static_cast<void>(std::fflush(stream_));
    /* The restore is the destructor's best effort: if it fails the stream keeps pointing at the file, so the file
       stays behind as the only record of what was captured. */
    if (::dup2(saved_fd_, ::fileno(stream_)) < 0) {
        ::close(saved_fd_);
        return;
    }
    ::close(saved_fd_);
    /* A destructor cannot report a removal failure: the file stays behind, exactly as it does when the restore
       itself failed. */
    std::error_code remove_error;
    std::filesystem::remove(file_, remove_error);
}

std::string CaptureStream::contents() const {
    /* An inert capture (a null stream, an unopenable file) never redirected anything. */
    if (!valid()) return {};
    /* Same discard as in the destructor: what reached the file is what the caller gets to see. */
    static_cast<void>(std::fflush(stream_));
    std::ifstream in(file_);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

} // namespace aw::smlq_sfw::platform
