/** @file private_dir.cpp The Win32 half of ensure_private_directory: create the directory, then replace the leaf's
    DACL with a protected one that grants its owner full access and nobody else anything. An inherited or
    hand-written grant to anyone else is what `tightened` reports; the parents keep the ACLs they arrived with,
    since only the leaf holds the session. */

#include "platform/private_dir.hpp"

#include <system_error>
#include <string>

#include <windows.h>
#include <aclapi.h>

namespace aw::smlq_sfw::platform {

namespace fs = std::filesystem;

namespace {

std::error_code last_error() {
    return std::error_code(static_cast<int>(GetLastError()), std::system_category());
}

/* A deny ACE grants nothing, so it cannot be a foreign grant. These are the two a directory's DACL carries. */
bool is_deny(const ACE_HEADER& header) {
    return header.AceType == ACCESS_DENIED_ACE_TYPE || header.AceType == ACCESS_DENIED_OBJECT_ACE_TYPE;
}

/* Whether the DACL lets anyone but `owner` in. A null DACL grants every user full access, so it answers yes. */
std::expected<bool, std::error_code> grants_foreign_access(PACL dacl, PSID owner) {
    if (dacl == nullptr) return true;
    for (DWORD index = 0; index < dacl->AceCount; ++index) {
        LPVOID entry = nullptr;
        if (!GetAce(dacl, index, &entry)) return std::unexpected(last_error());
        const auto* header = static_cast<const ACE_HEADER*>(entry);
        if (is_deny(*header)) continue;
        /* Any other form (an object ACE, an exotic deny) keeps its trustee where a plain compare cannot see it, so
           it counts as foreign: the DACL is replaced either way, and under-reporting would leave the Warn unspoken. */
        if (header->AceType != ACCESS_ALLOWED_ACE_TYPE) return true;
        /* The trustee of an ACCESS_ALLOWED_ACE begins at SidStart; the ACE_HEADER layout documents that. */
        auto* ace = static_cast<ACCESS_ALLOWED_ACE*>(entry);
        if (!EqualSid(owner, reinterpret_cast<PSID>(&ace->SidStart))) return true;
    }
    return false;
}

/* Replaces the leaf's DACL with one ACE: the owner's full access, inherited by everything created inside, and
   protected from the parent's propagation. The mask is FILE_ALL_ACCESS, the specific rights GENERIC_ALL maps to for a
   file object, never GENERIC_ALL itself: the system stores a generic inheritable ACE on a container as two ACEs — an
   inherit-only one that carries the generic mask down and an effective one with the rights mapped — so the leaf would
   hold two entries where this function promises one. `path` is an owned copy because SetNamedSecurityInfoW takes it as
   an LPWSTR it may not write through. */
std::error_code make_owner_only(std::wstring path, PSID owner) {
    const auto size =
        static_cast<DWORD>(sizeof(ACL) + sizeof(ACCESS_ALLOWED_ACE) - sizeof(DWORD) + GetLengthSid(owner));
    auto* acl = static_cast<PACL>(LocalAlloc(LPTR, size));
    if (acl == nullptr) return std::make_error_code(std::errc::not_enough_memory);

    std::error_code result;
    if (!InitializeAcl(acl, size, ACL_REVISION) ||
        !AddAccessAllowedAceEx(acl, ACL_REVISION, CONTAINER_INHERIT_ACE | OBJECT_INHERIT_ACE, FILE_ALL_ACCESS, owner)) {
        result = last_error();
    } else {
        const DWORD status = SetNamedSecurityInfoW(path.data(), SE_FILE_OBJECT,
                                                   DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
                                                   nullptr, nullptr, acl, nullptr);
        if (status != ERROR_SUCCESS) result = std::error_code(static_cast<int>(status), std::system_category());
    }
    LocalFree(acl);
    return result;
}

} // namespace

std::expected<PrivateDirectory, std::error_code> ensure_private_directory(const fs::path& path) {
    /* Parents, if any had to be made, keep the ACLs they inherited: only the leaf holds the sensitive files. As on
     * POSIX, a leaf born here is briefly covered by what its parent grants until the DACL below replaces it, and
     * nothing is written into it before the caller goes on. */
    std::error_code ec;
    PrivateDirectory result;
    result.created = fs::create_directories(path, ec);
    if (ec) return std::unexpected(ec);

    /* create_directories leaves a regular file in its place alone; the caller must not proceed with it. */
    const auto status = fs::status(path, ec);
    if (ec) return std::unexpected(ec);
    if (!fs::is_directory(status)) return std::unexpected(std::make_error_code(std::errc::not_a_directory));

    /* One call for the owner the new DACL keeps and the DACL that says whether anyone else was let in. */
    PSID owner = nullptr;
    PACL dacl = nullptr;
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    std::wstring name = path.native();
    if (GetNamedSecurityInfoW(name.data(), SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION,
                              &owner, nullptr, &dacl, nullptr, &descriptor) != ERROR_SUCCESS) {
        return std::unexpected(last_error());
    }

    const auto foreign = grants_foreign_access(dacl, owner);
    if (!foreign) {
        const std::error_code error = foreign.error();
        LocalFree(descriptor);
        return std::unexpected(error);
    }

    /* A directory created here is written whether or not its inherited DACL happens to be private already: the
     * caller must not depend on a parent's ACL. */
    const std::error_code written = (*foreign || result.created) ? make_owner_only(name, owner) : std::error_code{};
    LocalFree(descriptor);
    if (written) return std::unexpected(written);

    result.tightened = !result.created && *foreign;
    return result;
}

} // namespace aw::smlq_sfw::platform
