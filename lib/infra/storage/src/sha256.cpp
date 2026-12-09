/** @file sha256.cpp FIPS 180-4 SHA-256: the compression function, the padding of the last one or two blocks, and the
    digest as lowercase hex */

#include "sha256.hpp"

#include <fmt/core.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace aw::smlq_sfw::infra::storage {

namespace {

/* The 64 round constants: the first 32 bits of the fractional parts of the cube roots of the first 64 primes. */
constexpr std::array<std::uint32_t, 64> kRound{
    0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU, 0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U,
    0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U, 0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U,
    0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU, 0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU,
    0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U, 0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U,
    0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U, 0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U,
    0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U, 0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U,
    0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
    0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U, 0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U};
/* The initial state: the first 32 bits of the fractional parts of the square roots of the first eight primes. */
constexpr std::array<std::uint32_t, 8> kInitial{0x6a09e667U, 0xbb67ae85U, 0x3c6ef372U, 0xa54ff53aU,
                                                0x510e527fU, 0x9b05688cU, 0x1f83d9abU, 0x5be0cd19U};

std::uint32_t rotr(std::uint32_t value, unsigned bits) {
    return (value >> bits) | (value << (32U - bits));
}

/* One 64-byte block, big-endian words, 64 rounds, into the running state. */
void compress(std::array<std::uint32_t, 8>& state, const std::uint8_t* block) {
    std::array<std::uint32_t, 64> words{};
    for (std::size_t index = 0; index < 16; ++index) {
        const auto at = index * 4;
        words.at(index) = (static_cast<std::uint32_t>(block[at]) << 24U) |
                          (static_cast<std::uint32_t>(block[at + 1]) << 16U) |
                          (static_cast<std::uint32_t>(block[at + 2]) << 8U) | static_cast<std::uint32_t>(block[at + 3]);
    }
    for (std::size_t index = 16; index < words.size(); ++index) {
        const auto w15 = words.at(index - 15);
        const auto w2 = words.at(index - 2);
        const auto small0 = rotr(w15, 7U) ^ rotr(w15, 18U) ^ (w15 >> 3U);
        const auto small1 = rotr(w2, 17U) ^ rotr(w2, 19U) ^ (w2 >> 10U);
        words.at(index) = words.at(index - 16) + small0 + words.at(index - 7) + small1;
    }

    auto a = state.at(0);
    auto b = state.at(1);
    auto c = state.at(2);
    auto d = state.at(3);
    auto e = state.at(4);
    auto f = state.at(5);
    auto g = state.at(6);
    auto h = state.at(7);
    for (std::size_t index = 0; index < words.size(); ++index) {
        const auto big1 = rotr(e, 6U) ^ rotr(e, 11U) ^ rotr(e, 25U);
        const auto choose = (e & f) ^ (~e & g);
        const auto temp1 = h + big1 + choose + kRound.at(index) + words.at(index);
        const auto big0 = rotr(a, 2U) ^ rotr(a, 13U) ^ rotr(a, 22U);
        const auto majority = (a & b) ^ (a & c) ^ (b & c);
        const auto temp2 = big0 + majority;
        h = g;
        g = f;
        f = e;
        e = d + temp1;
        d = c;
        c = b;
        b = a;
        a = temp1 + temp2;
    }
    state.at(0) += a;
    state.at(1) += b;
    state.at(2) += c;
    state.at(3) += d;
    state.at(4) += e;
    state.at(5) += f;
    state.at(6) += g;
    state.at(7) += h;
}

} // namespace

std::string sha256_hex(std::string_view bytes) {
    std::array<std::uint32_t, 8> state = kInitial;
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast) — the digest is over bytes, whatever the buffer's type
    const auto* data = reinterpret_cast<const std::uint8_t*>(bytes.data());
    std::size_t offset = 0;
    for (; offset + 64 <= bytes.size(); offset += 64)
        compress(state, data + offset);

    /* The padding: 0x80, zeros, and the length in bits big-endian in the last eight bytes — one block when the tail
       leaves room for the length, a second when it does not. */
    const std::size_t remaining = bytes.size() - offset;
    std::array<std::uint8_t, 128> tail{};
    if (remaining > 0) std::memcpy(tail.data(), data + offset, remaining);
    tail.at(remaining) = 0x80U;
    const std::size_t blocks = remaining + 1 + 8 <= 64 ? 1 : 2;
    const auto bits = static_cast<std::uint64_t>(bytes.size()) * 8U;
    for (std::size_t index = 0; index < 8; ++index) {
        tail.at(((blocks * 64) - 8) + index) = static_cast<std::uint8_t>((bits >> (56U - (8U * index))) & 0xFFU);
    }
    compress(state, tail.data());
    if (blocks == 2) compress(state, tail.data() + 64);

    std::string hex;
    hex.reserve(state.size() * 8);
    for (const auto word : state)
        hex += fmt::format("{:08x}", word);
    return hex;
}

} // namespace aw::smlq_sfw::infra::storage
