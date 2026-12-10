/** @file fd_stream.cpp The Win32 half of CaptureStream: _dup saves the C stream's descriptor, _dup2 points it at
    the temporary file for the object's lifetime, and the destructor restores and flushes. */

#include "platform/fd_stream.hpp"

#include <fcntl.h>
#include <io.h>
#include <share.h>
#include <sys/stat.h>

#include <cstdio>
#include <fstream>
#include <system_error>
#include <utility>

namespace aw::smlq_sfw::platform {

/* fopen, _wopen and open are all C4996 under /W4; _wsopen_s is the one descriptor open the CRT offers without
 * that warning. The descriptor comes back through the pointer and the error code is the return, with -1 written
 * through the pointer on failure. */

CaptureStream::CaptureStream(std::FILE* stream, std::filesystem::path file)
    : stream_(stream),
      file_(std::move(file)) {
    /* A null stream has no descriptor to redirect: the object stays inert and valid() reports it. */
    if (stream_ == nullptr) return;
    int fd = -1;
    if (_wsopen_s(&fd, file_.c_str(), _O_WRONLY | _O_CREAT | _O_TRUNC, _SH_DENYNO, _S_IREAD | _S_IWRITE) != 0 ||
        fd < 0) {
        return;
    }
    const int target = _fileno(stream_);
    saved_fd_ = _dup(target);
    if (saved_fd_ < 0) {
        _close(fd);
        return;
    }
    if (_dup2(fd, target) < 0) {
        _close(saved_fd_);
        saved_fd_ = -1;
        _close(fd);
        return;
    }
    _close(fd);
}

CaptureStream::~CaptureStream() {
    if (!valid()) return;
    /* A failed flush leaves the file short; a destructor has nowhere to report it. */
    static_cast<void>(std::fflush(stream_));
    /* The restore is the destructor's best effort: if it fails the stream keeps pointing at the file, so the file
       stays behind as the only record of what was captured. */
    if (_dup2(saved_fd_, _fileno(stream_)) < 0) {
        _close(saved_fd_);
        return;
    }
    _close(saved_fd_);
    /* A destructor cannot report a removal failure: the file stays behind, exactly as it does when the restore
       itself failed. */
    std::error_code remove_error;
    std::filesystem::remove(file_, remove_error);
}

std::string CaptureStream::contents() const {
    /* An inert capture (a null stream, an unopenable file) never redirected anything. */
    if (!valid()) return {};
    static_cast<void>(std::fflush(stream_));
    std::ifstream in(file_);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

} // namespace aw::smlq_sfw::platform
