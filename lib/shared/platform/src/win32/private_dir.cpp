/** @file private_dir.cpp The Win32 half of ensure_private_directory: create the directory under its parent's ACL
    and never report `tightened` — the owner-only DACL is the open item win32_test.cpp would pin once a Windows
    runner can assert it. */

#include "platform/private_dir.hpp"

#include <system_error>

namespace aw::smlq_sfw::platform {

std::expected<PrivateDirectory, std::error_code> ensure_private_directory(const std::filesystem::path& path) {
    /* ponytail: the POSIX half restricts the directory to its owner; the Windows equivalent is a DACL granting
       only the current user (SetNamedSecurityInfoW), which has never been exercised against a real Windows here,
       so this half does what every earlier version did — create the directory under its parent's ACL — and never
       reports `tightened`. Add the DACL in tests/win32_test.cpp's reach when a Windows runner can assert it. */
    std::error_code ec;
    PrivateDirectory result;
    result.created = std::filesystem::create_directories(path, ec);
    if (ec) return std::unexpected(ec);
    return result;
}

} // namespace aw::smlq_sfw::platform
