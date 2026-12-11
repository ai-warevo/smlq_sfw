/** @file sha256_test.cpp the digest against the standard's vectors and the padding's block boundaries */

/* The implementation is only worth its lines if it is the algorithm: FIPS 180-4's own vectors, plus the lengths where
   the padding crosses a block — 55, 56, 63, 64, 65, 119, 120 and 128 bytes — compared digit for digit. */

#include "sha256/sha256.hpp"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace aw::smlq_sfw::shared {
namespace {

std::string digest_of(std::string_view data) {
    Sha256 hasher;
    hasher.update(data);
    const auto digest = hasher.finish();
    std::string text;
    text.reserve(digest.size() * 2);
    for (const auto byte : digest) {
        constexpr std::array<char, 16> kDigits{'0', '1', '2', '3', '4', '5', '6', '7',
                                               '8', '9', 'a', 'b', 'c', 'd', 'e', 'f'};
        text.push_back(kDigits.at(byte >> 4U));
        text.push_back(kDigits.at(byte & 0x0fU));
    }
    return text;
}

} // namespace

TEST_CASE("sha256: the digest is SHA-256 of the standard's vectors", "[sha256]") {
    CHECK(digest_of("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(digest_of("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(digest_of("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") ==
          "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    CHECK(digest_of(std::string(1'000'000, 'a')) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
}

/* Where the padding is decided: 55 bytes still leave room in the block, 56 forces a second one, 64 is a full block
   with nothing buffered, and 119/120 straddle the same boundary one block later. */
TEST_CASE("sha256: the digest pads at every block boundary", "[sha256]") {
    const std::array<std::pair<std::size_t, std::string_view>, 8> cases{{
        {55, "d5e285683cd4efc02d021a5c62014694958901005d6f71e89e0989fac77e4072"},
        {56, "04c26261370ee7541549d16dee320c723e3fd14671e66a099afe0a377c16888e"},
        {63, "75220b47218278e656f2013bb8f0c455a25eaf01e86c64924e9d48d89776d6f2"},
        {64, "7ce100971f64e7001e8fe5a51973ecdfe1ced42befe7ee8d5fd6219506b5393c"},
        {65, "9537c5fdf120482f7d58d25e9ed583f52c02b4e304ea814db1633ad565aed7e9"},
        {119, "000b48d4edf0fa7bee3c6236ecd2785baa5db4eeb8bb54341b029e0d9fa5fb0c"},
        {120, "13f05a0b594787f5ecd315edc96141bd3243203d1b7d4f0836f37308b276ba98"},
        {128, "24da1b81d0b16df6428eee73c69fcb2a93c76bc6df706f0c6670fe6bfe800464"},
    }};
    for (const auto& [length, expected] : cases) {
        INFO("length: " << length);
        CHECK(digest_of(std::string(length, 'x')) == expected);
    }
}

/* The one-shot form is what every caller keys by: the same digest, lowercase hex, for a buffer of any length. */
TEST_CASE("sha256: the one-shot form is the streamed digest as lowercase hex", "[sha256]") {
    CHECK(sha256_hex("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(sha256_hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(sha256_hex(std::string(1'000'000, 'a')) ==
          "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    CHECK(sha256_hex(std::string(64, 'a')) == "ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb");
    CHECK(sha256_hex(std::string(200, 'a')) == "c2a908d98f5df987ade41b5fce213067efbcc21ef2240212a41e54b5e7c28ae5");
}

/* The digest is streamed, so the same bytes in pieces must be the same digest: that is what the cache key relies on
   when it feeds the model and then the audio. */
TEST_CASE("sha256: a streamed digest does not depend on where the pieces split", "[sha256]") {
    Sha256 whole;
    whole.update("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq");
    const auto expected = whole.finish();

    Sha256 pieces;
    pieces.update("abcdbcdecdefdefg");
    pieces.update("");
    pieces.update("efghfghighijhijkijkljklmklmnlmnomnopnopq");
    CHECK(pieces.finish() == expected);
}

} // namespace aw::smlq_sfw::shared
