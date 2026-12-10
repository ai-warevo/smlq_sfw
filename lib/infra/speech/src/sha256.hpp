/** @file sha256.hpp Sha256 — the streaming digest the transcript cache keys notes by (FIPS 180-4) */

#ifndef INFRA_SPEECH_SHA256_HPP
#define INFRA_SPEECH_SHA256_HPP

/* Private to infra/speech. Why it is here and not a library: the only thing this module needs a digest for is a cache
   key, and libcrypto's one-time initialisation allocates state it never frees until `OPENSSL_cleanup` — LeakSanitizer
   reports it, and the build would have to carry a suppression for a hash. SHA-256 is a published algorithm with
   published vectors, no key and no secret, and its test pins those vectors, so the honest trade is a hundred lines of
   it rather than a dependency, a suppression and a leak. */

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace aw::smlq_sfw::infra::speech {

/* One digest, streamed: `update` as often as the caller likes, `finish` once. Each `finish` also returns the digest of
   everything handed over so far — the one-shot use is `update` then `finish`. */
class Sha256 {
public:
    Sha256();

    void update(std::string_view data);

    [[nodiscard]] std::array<std::uint8_t, 32> finish();

private:
    /* The bytes as an untyped pointer: both callers hand over a different type, and memcpy takes void. */
    void absorb(const void* data, std::size_t size);
    void compress(const std::uint8_t* block);

    std::array<std::uint32_t, 8> state_;
    std::array<std::uint8_t, 64> block_{};
    std::size_t buffered_ = 0;
    std::uint64_t bits_ = 0;
};

} // namespace aw::smlq_sfw::infra::speech

#endif // INFRA_SPEECH_SHA256_HPP
