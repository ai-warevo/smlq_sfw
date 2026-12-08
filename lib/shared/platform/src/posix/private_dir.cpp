/** @file private_dir.cpp The POSIX half of ensure_private_directory: create the directory, then replace its mode
    with owner_all — the parents keep the umask's mode, and only the leaf that holds the session is restricted. */

#include "platform/private_dir.hpp"

#include <system_error>

namespace aw::smlq_sfw::platform {

namespace fs = std::filesystem;

std::expected<PrivateDirectory, std::error_code> ensure_private_directory(const fs::path& path) {
    /* Parents, if any had to be made, keep the umask's mode: only the leaf holds the sensitive files. A leaf
     * born here gets the umask's mode too (0755 with the usual 022) for the instant until the chmod below;
     * nothing is written into it before the caller goes on. */
    std::error_code ec;
    PrivateDirectory result;
    result.created = fs::create_directories(path, ec);
    if (ec) return std::unexpected(ec);

    /* status() follows a symlink, as TDLib's own open does: the directory that ends up holding the session is
     * the one checked, not the link. */
    const auto status = fs::status(path, ec);
    if (ec) return std::unexpected(ec);
    if (!fs::is_directory(status)) return std::unexpected(std::make_error_code(std::errc::not_a_directory));

    constexpr auto kOthers = fs::perms::group_all | fs::perms::others_all;
    result.tightened = !result.created && (status.permissions() & kOthers) != fs::perms::none;

    fs::permissions(path, fs::perms::owner_all, fs::perm_options::replace, ec);
    if (ec) return std::unexpected(ec);
    return result;
}

} // namespace aw::smlq_sfw::platform
