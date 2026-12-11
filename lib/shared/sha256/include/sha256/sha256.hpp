/** @file sha256.hpp Sha256 — the streaming digest (FIPS 180-4), and the lowercase-hex one-shot sha256_hex */

#ifndef SHARED_SHA256_SHA256_HPP
#define SHARED_SHA256_SHA256_HPP

/* A dependency-free capability, so a `shared/` leaf. Why it is here and not a library: the tree needs a digest for
   cache keys and import identities, and libcrypto's one-time initialisation allocates state it never frees until
   `OPENSSL_cleanup` — LeakSanitizer reports it, and the build would have to carry a suppression for a hash. SHA-256 is
   a published algorithm with published vectors, no key and no secret, and its test pins those vectors, so the honest
   trade is a hundred lines of it rather than a dependency, a suppression and a leak. */

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace aw::smlq_sfw::shared {

/* One digest, streamed: `update` as often as the caller likes, `finish` once. `finish` returns the digest of
   everything handed over so far — the one-shot use is `sha256_hex`. */
class Sha256 {
public:
    Sha256();

    void update(std::string_view data);

    [[nodiscard]] std::array<std::uint8_t, 32> finish();

private:
    /* The bytes as an untyped pointer: the callers hand over different types, and memcpy takes void. */
    void absorb(const void* data, std::size_t size);
    void compress(const std::uint8_t* block);

    std::array<std::uint32_t, 8> state_;
    std::array<std::uint8_t, 64> block_{};
    std::size_t buffered_ = 0;
    std::uint64_t bits_ = 0;
};

/* The digest of `data` as 64 lowercase hex digits: the identity a history import or a cached transcript is keyed
   by. */
[[nodiscard]] std::string sha256_hex(std::string_view data);

} // namespace aw::smlq_sfw::shared

#endif // SHARED_SHA256_SHA256_HPP
