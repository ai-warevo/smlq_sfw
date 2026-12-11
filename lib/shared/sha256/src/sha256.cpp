/** @file sha256.cpp FIPS 180-4: the compression function, the block buffer and the length padding */

#include "sha256/sha256.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>

namespace aw::smlq_sfw::shared {
namespace {

/* The first 32 bits of the fractional parts of the cube roots of the first sixty-four primes — the standard's table,
   spelled out so the algorithm is readable against FIPS 180-4 § 4.2.2. */
constexpr std::array<std::uint32_t, 64> kRound{
    0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU, 0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U,
    0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U, 0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U,
    0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU, 0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU,
    0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U, 0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U,
    0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U, 0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U,
    0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U, 0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U,
    0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
    0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U, 0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U};

/* The first 32 bits of the fractional parts of the square roots of the first eight primes: the initial hash value of
   FIPS 180-4 § 5.3.3. */
constexpr std::array<std::uint32_t, 8> kInitial{0x6a09e667U, 0xbb67ae85U, 0x3c6ef372U, 0xa54ff53aU,
                                                0x510e527fU, 0x9b05688cU, 0x1f83d9abU, 0x5be0cd19U};

/* The standard's rotations, on the type it defines them for. */
[[nodiscard]] constexpr std::uint32_t rotr(std::uint32_t value, unsigned count) {
    return (value >> count) | (value << (32U - count));
}

[[nodiscard]] constexpr std::uint32_t choose(std::uint32_t x, std::uint32_t y, std::uint32_t z) {
    return (x & y) ^ (~x & z);
}

[[nodiscard]] constexpr std::uint32_t majority(std::uint32_t x, std::uint32_t y, std::uint32_t z) {
    return (x & y) ^ (x & z) ^ (y & z);
}

} // namespace

Sha256::Sha256()
    : state_(kInitial) {}

void Sha256::update(std::string_view data) {
    /* The message length in bits is what the padding carries, so it is counted here and not in absorb: the pad itself
       is not part of the message. */
    bits_ += static_cast<std::uint64_t>(data.size()) * 8U;
    absorb(data.data(), data.size());
}

std::array<std::uint8_t, 32> Sha256::finish() {
    /* 0x80, then zeros until the block is 56 bytes long, then the length in bits big-endian: one or two blocks, which
       the 72-byte scratch covers (a pad is at most 64 bytes). */
    std::array<std::uint8_t, 72> padding{};
    padding.at(0) = 0x80U;
    const auto remainder = buffered_ % block_.size();
    const auto pad_length = remainder < 56 ? 56 - remainder : 120 - remainder;
    for (std::size_t i = 0; i < 8; ++i) {
        padding.at(pad_length + i) = static_cast<std::uint8_t>((bits_ >> (56U - (8U * i))) & 0xffU);
    }
    absorb(padding.data(), pad_length + 8);

    std::array<std::uint8_t, 32> digest{};
    for (std::size_t word = 0; word < state_.size(); ++word) {
        const auto value = state_.at(word);
        for (std::size_t byte = 0; byte < 4; ++byte) {
            digest.at((word * 4) + byte) = static_cast<std::uint8_t>((value >> (24U - (8U * byte))) & 0xffU);
        }
    }
    return digest;
}

void Sha256::absorb(const void* data, std::size_t size) {
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    while (size > 0) {
        const auto take = std::min(size, block_.size() - buffered_);
        std::memcpy(block_.data() + buffered_, bytes, take);
        buffered_ += take;
        bytes += take;
        size -= take;
        if (buffered_ == block_.size()) {
            compress(block_.data());
            buffered_ = 0;
        }
    }
}

/* FIPS 180-4 § 6.2.2, one 512-bit block at a time: the message schedule, then sixty-four rounds over eight working
   words, then the addition back into the state. */
void Sha256::compress(const std::uint8_t* block) {
    std::array<std::uint32_t, 64> schedule{};
    for (std::size_t i = 0; i < 16; ++i) {
        const auto at = i * 4;
        schedule.at(i) = (static_cast<std::uint32_t>(block[at]) << 24U) |
                         (static_cast<std::uint32_t>(block[at + 1]) << 16U) |
                         (static_cast<std::uint32_t>(block[at + 2]) << 8U) | static_cast<std::uint32_t>(block[at + 3]);
    }
    for (std::size_t i = 16; i < schedule.size(); ++i) {
        const auto first = schedule.at(i - 15);
        const auto second = schedule.at(i - 2);
        const auto sigma0 = rotr(first, 7) ^ rotr(first, 18) ^ (first >> 3U);
        const auto sigma1 = rotr(second, 17) ^ rotr(second, 19) ^ (second >> 10U);
        schedule.at(i) = schedule.at(i - 16) + sigma0 + schedule.at(i - 7) + sigma1;
    }

    auto a = state_.at(0);
    auto b = state_.at(1);
    auto c = state_.at(2);
    auto d = state_.at(3);
    auto e = state_.at(4);
    auto f = state_.at(5);
    auto g = state_.at(6);
    auto h = state_.at(7);
    for (std::size_t i = 0; i < kRound.size(); ++i) {
        const auto sum1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
        const auto temporary1 = h + sum1 + choose(e, f, g) + kRound.at(i) + schedule.at(i);
        const auto sum0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
        const auto temporary2 = sum0 + majority(a, b, c);
        h = g;
        g = f;
        f = e;
        e = d + temporary1;
        d = c;
        c = b;
        b = a;
        a = temporary1 + temporary2;
    }
    state_.at(0) += a;
    state_.at(1) += b;
    state_.at(2) += c;
    state_.at(3) += d;
    state_.at(4) += e;
    state_.at(5) += f;
    state_.at(6) += g;
    state_.at(7) += h;
}

/* The 32 bytes as 64 lowercase hex digits, the way every digest in this tree is written. */
std::string sha256_hex(std::string_view data) {
    Sha256 hasher;
    hasher.update(data);
    constexpr std::array<char, 16> kDigits{'0', '1', '2', '3', '4', '5', '6', '7',
                                           '8', '9', 'a', 'b', 'c', 'd', 'e', 'f'};
    std::string text;
    text.reserve(64);
    for (const auto byte : hasher.finish()) {
        text.push_back(kDigits.at(byte >> 4U));
        text.push_back(kDigits.at(byte & 0x0fU));
    }
    return text;
}

} // namespace aw::smlq_sfw::shared
