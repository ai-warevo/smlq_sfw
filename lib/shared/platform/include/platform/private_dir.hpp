/** @file private_dir.hpp ensure_private_directory (session directory, owner-only on POSIX) */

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
    /* It already existed with access for group or others and was restricted to the owner. */
    bool tightened = false;
};

/** Makes `path` a directory — creating it and any missing parents — that only the owner may enter, and reports
 *  what it had to do. POSIX: mode 0700; an existing directory with group or other bits is chmod'ed (`tightened`).
 *  Windows: the directory is created with its parent's ACL; the restriction is not implemented on that half.
 *  Failure (a read-only parent, a regular file in its place) is reported through the error code. */
[[nodiscard]] std::expected<PrivateDirectory, std::error_code>
ensure_private_directory(const std::filesystem::path& path);

} // namespace aw::smlq_sfw::platform

#endif // PLATFORM_PRIVATE_DIR_HPP
