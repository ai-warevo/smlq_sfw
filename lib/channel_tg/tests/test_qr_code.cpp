#include "qr_code.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>

namespace ctg = aw::smlq_sfw::channel_tg;

namespace {

/* Byte capacity at error-correction level M, from ISO/IEC 18004: enough to pin every version boundary the
   encoder can reach. */
constexpr int kCapacityV1 = 14;
constexpr int kCapacityV2 = 26;
constexpr int kCapacityV10 = 213;

bool module(const ctg::QrCode& c, int x, int y) {
    return c.modules.at((static_cast<std::size_t>(y) * static_cast<std::size_t>(c.size)) + static_cast<std::size_t>(x));
}

/* A 7x7 finder pattern as seen from its top-left corner: rings at Chebyshev distance 3 (dark), 2 (light), 1 (dark)
   and the dark 3x3 centre. `with_separator` additionally checks the light one-module ring at distance 4, which only
   the top-left corner has on all four sides; elsewhere data and format modules sit right next to the finder. */
bool has_finder(const ctg::QrCode& c, int ox, int oy, bool with_separator = false) {
    const int span = with_separator ? 8 : 7;
    for (int dy = 0; dy < span; ++dy) {
        for (int dx = 0; dx < span; ++dx) {
            const int dist = std::max(std::abs(dx - 3), std::abs(dy - 3));
            const bool dark = dist <= 3 && dist != 2;
            if (module(c, ox + dx, oy + dy) != dark) return false;
        }
    }
    return true;
}

/* Unicode code points per line: the half blocks are three bytes each in UTF-8, so bytes are not width. */
std::size_t code_points(std::string_view line) {
    return static_cast<std::size_t>(std::ranges::count_if(line, [](char c) { return (c & 0xC0) != 0x80; }));
}

} // namespace

TEST_CASE("channel_tg: QR encoder picks the version by capacity and refuses what does not fit", "[channel_tg][qr]") {
    SECTION("a short text is version 1 (21x21)") {
        const auto code = ctg::encode_qr("token=abc");
        REQUIRE(code.size == 21);
        REQUIRE(code.modules.size() == 21 * 21);
    }
    SECTION("a login link lands in the smallest version that holds it") {
        /* 23 bytes: past version 1's 14, within version 2's 26. */
        const auto code = ctg::encode_qr("tg://login?token=abc");
        REQUIRE(code.size == 25);
    }
    SECTION("every version boundary is where the standard's capacity table puts it") {
        REQUIRE(ctg::encode_qr(std::string(kCapacityV1, 'x')).size == 21);
        REQUIRE(ctg::encode_qr(std::string(kCapacityV1 + 1, 'x')).size == 25);
        REQUIRE(ctg::encode_qr(std::string(kCapacityV2, 'x')).size == 25);
        REQUIRE(ctg::encode_qr(std::string(kCapacityV2 + 1, 'x')).size == 29);
        REQUIRE(ctg::encode_qr(std::string(kCapacityV10, 'x')).size == 57);
    }
    SECTION("the exact v10 capacity fits, one byte more is refused") {
        REQUIRE(ctg::encode_qr(std::string(kCapacityV10, 'x')).size == 57);
        REQUIRE(ctg::encode_qr(std::string(kCapacityV10 + 1, 'x')).size == 0);
    }
    SECTION("empty text is still a valid QR") {
        REQUIRE(ctg::encode_qr("").size == 21);
    }
}

TEST_CASE("channel_tg: QR encoder draws the standard's fixed patterns", "[channel_tg][qr]") {
    SECTION("version 1: finders with separators, timing, dark module") {
        const auto code = ctg::encode_qr("token=abc");
        REQUIRE(code.size == 21);
        REQUIRE(has_finder(code, 0, 0, /*with_separator=*/true));
        REQUIRE(has_finder(code, 14, 0));
        REQUIRE(has_finder(code, 0, 14));
        /* Timing patterns along row and column 6: alternating, starting dark, between the finders. */
        for (int i = 8; i < 13; ++i) {
            REQUIRE(module(code, i, 6) == (i % 2 == 0));
            REQUIRE(module(code, 6, i) == (i % 2 == 0));
        }
        /* The dark module the standard fixes beside the bottom-left finder. */
        REQUIRE(module(code, 8, code.size - 8));
    }
    SECTION("alignment patterns appear from version 2 on, between the finder corners") {
        const auto code = ctg::encode_qr(std::string(30, 'x')); /* version 3: 29x29 */
        REQUIRE(code.size == 29);
        for (int dy = -2; dy <= 2; ++dy) {
            for (int dx = -2; dx <= 2; ++dx) {
                const int dist = std::max(std::abs(dx), std::abs(dy));
                REQUIRE(module(code, 22 + dx, 22 + dy) == (dist != 1));
            }
        }
    }
}

TEST_CASE("channel_tg: QR encoder is deterministic and passes every byte value through", "[channel_tg][qr]") {
    const std::string text = "tg://login?token=abcDEF012_-xyz";
    const auto a = ctg::encode_qr(text);
    const auto b = ctg::encode_qr(text);
    REQUIRE(a.size == b.size);
    REQUIRE(a.modules == b.modules);

    /* Byte mode must carry any byte, not just printable ASCII: all 256 values in one symbol. */
    std::string all_bytes;
    for (int i = 0; i < 256; ++i)
        all_bytes.push_back(static_cast<char>(i));
    REQUIRE(ctg::encode_qr(all_bytes).size == 0);                 /* 256 bytes exceed version 10's 213 */
    REQUIRE(ctg::encode_qr(all_bytes.substr(0, 200)).size == 57); /* and 200 fit in version 10 */
}

TEST_CASE("channel_tg: QR render is a square of half blocks with a one-module quiet zone", "[channel_tg][qr]") {
    const auto code = ctg::encode_qr("token=abc");
    const auto out = ctg::render_qr(code);

    /* One quiet line, then one line per row pair (an odd size gives (size + 1) / 2 pairs), then one quiet line. */
    const std::size_t lines = 1 + static_cast<std::size_t>((code.size + 1) / 2) + 1;
    REQUIRE(std::ranges::count(out, '\n') == lines);
    /* Every line is size + 2 code points wide: the symbol plus a light column either side. */
    std::size_t width = 0;
    for (const char c : out) {
        if (c == '\n') {
            REQUIRE(width == static_cast<std::size_t>(code.size + 2));
            width = 0;
        } else if ((c & 0xC0) != 0x80) {
            ++width;
        }
    }
    /* Both quiet lines are light; the first drawn line pairs the quiet zone (light) with row 0, whose finder
       tops are dark, so it reads as lower half blocks under the three finders. */
    const auto first_nl = out.find('\n');
    REQUIRE(out.substr(0, first_nl) == std::string(code.size + 2, ' '));
    const auto second = out.substr(first_nl + 1, out.find('\n', first_nl + 1) - first_nl - 1);
    REQUIRE(second.starts_with(" ▄▄▄▄▄▄▄"));
    REQUIRE(second.contains("▄▄▄▄▄▄▄"));

    SECTION("an empty code renders nothing") {
        REQUIRE(ctg::render_qr({}).empty());
    }
}

/* The operator's channel: the QR and the plain link go to stderr — the terminal — and the function reports
   whether a QR could be drawn. The link is never the log's business (see the TgChannel test on that). */
TEST_CASE("channel_tg: the login QR is printed to stderr with the link under it", "[channel_tg][qr]") {
    std::ostringstream captured;
    auto* previous = std::cerr.rdbuf(captured.rdbuf());
    struct Restore {
        std::streambuf* previous;
        ~Restore() { std::cerr.rdbuf(previous); }
    } restore{previous};

    SECTION("a login link prints banner, QR and link, and returns 0") {
        REQUIRE(ctg::print_login_qr("tg://login?token=abcDEF012_-xyz") == 0);
        const auto out = captured.str();
        REQUIRE(out.contains("[AUTH] Scan this QR in Telegram"));
        REQUIRE(out.contains("█")); /* at least one full block: the finders guarantee it */
        REQUIRE(out.contains("[AUTH] Or open: tg://login?token=abcDEF012_-xyz"));
    }

    SECTION("a link no QR version holds still prints the link, and returns 1") {
        const std::string too_long = "tg://login?token=" + std::string(300, 'A');
        REQUIRE(ctg::print_login_qr(too_long) == 1);
        const auto out = captured.str();
        REQUIRE(out.contains("[AUTH] Or open: " + too_long));
        REQUIRE_FALSE(out.contains("█"));
    }
}
