/** @file private_dir.hpp ensure_private_directory (session directory, owner-only) */

#ifndef PLATFORM_PRIVATE_DIR_HPP
#define PLATFORM_PRIVATE_DIR_HPP

#include <expected>
#include <filesystem>
#include <system_error>

namespace aw::smlq_sfw::platform {

/* What ensure_private_directory() found on arrival. */
struct PrivateDirectory {
    /* The directory did not exist and was created. */
    bool created = false;
    /* It already existed with access for someone other than the owner and was restricted to the owner. */
    bool tightened = false;
};

/** Makes `path` a directory — creating it and any missing parents — that only the owner may enter, and reports
 *  what it had to do. POSIX: mode 0700; an existing directory with group or other bits is chmod'ed (`tightened`).
 *  Windows: the leaf's DACL is replaced with a protected one that grants the owner full access and nobody else
 *  anything; an existing directory whose DACL let anyone else in is replaced and reported as `tightened`. Only the
 *  leaf is restricted on either half — the parents keep the modes and ACLs they arrived with. Failure (a read-only
 *  parent, a regular file in its place, a DACL that cannot be written) is reported through the error code. */
[[nodiscard]] std::expected<PrivateDirectory, std::error_code>
ensure_private_directory(const std::filesystem::path& path);

} // namespace aw::smlq_sfw::platform

#endif // PLATFORM_PRIVATE_DIR_HPP
