/** @file sha256.hpp sha256_hex — the lowercase-hex SHA-256 of a buffer, the identity a history import is keyed by */

#ifndef STORAGE_SHA256_HPP
#define STORAGE_SHA256_HPP

/* FIPS 180-4 SHA-256, in this module. The digest is the export's identity — an import resumes at its cursor and
   recognises a rerun by it — so it has to be collision-resistant; a checksum would not be. It is implemented here
   rather than taken from OpenSSL because a library should not call OPENSSL_cleanup() to satisfy a leak checker, and
   the one-time config registry OpenSSL keeps is reported as a leak on every test that hashes. docs/MEMORY.md pins the
   known-answer vectors this file's test asserts. */

#include <string>
#include <string_view>

namespace aw::smlq_sfw::infra::storage {

/* 64 lowercase hexadecimal characters: the digest of `bytes`, the empty buffer's included. */
[[nodiscard]] std::string sha256_hex(std::string_view bytes);

} // namespace aw::smlq_sfw::infra::storage

#endif // STORAGE_SHA256_HPP
