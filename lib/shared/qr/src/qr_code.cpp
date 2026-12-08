/** @file qr_code.cpp The standard's tables, Reed-Solomon, the bit buffer and the whole encode: version choice, the
    block split with its ECC, the interleaving and the mask choice; verified against the reference encoder. */

#include "qr/qr_code.hpp"

#include "qr_grid.hpp"

#include <algorithm>
#include <array>
#include <limits>
#include <span>
#include <utility>

namespace aw::smlq_sfw::qr {
namespace {

/* ----- the standard's tables, restricted to what this encoder emits: byte mode at level M, versions 1-10 ----- */

constexpr int kMinVersion = 1;
constexpr int kMaxVersion = 10;
/* Byte capacity of version 10 at level M: the largest input this encoder accepts. */
constexpr std::size_t kMaxBytes = 213;

/* ISO/IEC 18004, table 9: error-correction codewords per block, and the number of blocks, for level M. */
constexpr std::array<int, kMaxVersion + 1> kEccCodewordsPerBlock = {-1, 10, 16, 26, 18, 24, 16, 18, 22, 22, 26};
constexpr std::array<int, kMaxVersion + 1> kNumEccBlocks = {-1, 1, 1, 1, 2, 2, 4, 4, 4, 5, 5};

int raw_data_modules(int version) {
    int result = (((16 * version) + 128) * version) + 64;
    if (version >= 2) {
        const int num_align = (version / 7) + 2;
        result -= (((25 * num_align) - 10) * num_align) - 55;
        if (version >= 7) result -= 36;
    }
    return result;
}

int data_codewords(int version) {
    return (raw_data_modules(version) / 8) - (kEccCodewordsPerBlock.at(static_cast<std::size_t>(version)) *
                                              kNumEccBlocks.at(static_cast<std::size_t>(version)));
}

/* Byte mode's character-count field: 8 bits through version 9, 16 from version 10 on. */
int char_count_bits(int version) {
    return version <= 9 ? 8 : 16;
}

/* ----- Reed-Solomon over GF(2^8) with the QR polynomial 0x11D ----- */

std::uint8_t gf_mul(std::uint8_t x, std::uint8_t y) {
    int z = 0;
    for (int i = 7; i >= 0; --i) {
        z = (z << 1) ^ ((z >> 7) * 0x11D);
        z ^= ((y >> i) & 1) * x;
    }
    return static_cast<std::uint8_t>(z);
}

/* Coefficients of (x - a^0)(x - a^1)...(x - a^(degree-1)), highest power first, leading term omitted. */
std::vector<std::uint8_t> rs_divisor(int degree) {
    std::vector<std::uint8_t> result(static_cast<std::size_t>(degree));
    result.back() = 1;
    std::uint8_t root = 1;
    for (int i = 0; i < degree; ++i) {
        for (std::size_t j = 0; j < result.size(); ++j) {
            result.at(j) = gf_mul(result.at(j), root);
            if (j + 1 < result.size()) result.at(j) ^= result.at(j + 1);
        }
        root = gf_mul(root, 0x02);
    }
    return result;
}

std::vector<std::uint8_t> rs_remainder(std::span<const std::uint8_t> data, std::span<const std::uint8_t> divisor) {
    std::vector<std::uint8_t> result(divisor.size(), 0); /* the division register starts at zero */
    for (const std::uint8_t b : data) {
        const std::uint8_t factor = b ^ result.front();
        result.erase(result.begin());
        result.push_back(0);
        for (std::size_t i = 0; i < result.size(); ++i)
            result.at(i) ^= gf_mul(divisor.subspan(i, 1).front(), factor);
    }
    return result;
}

/* ----- bit buffer ----- */

struct BitBuffer {
    std::vector<std::uint8_t> bytes;
    int bit_length = 0;

    void append(int value, int length) {
        for (int i = length - 1; i >= 0; --i)
            append_bit(((value >> i) & 1) != 0);
    }
    void append_bit(bool bit) {
        if (bit_length % 8 == 0) bytes.push_back(0);
        if (bit) bytes.back() |= static_cast<std::uint8_t>(1 << (7 - (bit_length % 8)));
        ++bit_length;
    }
};

/* The data codewords: mode + count + payload, then the terminator, padding to a byte, and the standard's two
 * alternating pad bytes (0xEC, 0x11) up to the version's capacity. */
std::vector<std::uint8_t> encode_segments(std::string_view text, int version) {
    BitBuffer bb;
    bb.append(0x4, 4); /* byte mode */
    bb.append(static_cast<int>(text.size()), char_count_bits(version));
    for (const char c : text)
        bb.append(static_cast<unsigned char>(c), 8);
    bb.append(0, std::min(4, (data_codewords(version) * 8) - bb.bit_length)); /* terminator */

    if (bb.bit_length % 8 != 0) bb.append(0, 8 - (bb.bit_length % 8));
    for (std::uint8_t pad = 0xEC; bb.bytes.size() < static_cast<std::size_t>(data_codewords(version));
         pad ^= 0xEC ^ 0x11)
        bb.bytes.push_back(pad);
    return bb.bytes;
}

/* ----- the whole encode, at one version: the function patterns, the data split into blocks with its ECC, the
 * interleaving, and the mask with the lowest penalty ----- */

QrCode build(std::span<const std::uint8_t> data, int version) {
    Grid g(version);
    const int size = g.size();
    draw_function_patterns(g, version);

    /* Data is split into blocks of equal length, give or take one byte, each getting its own ECC. */
    const int num_blocks = kNumEccBlocks.at(static_cast<std::size_t>(version));
    const int ecc_len = kEccCodewordsPerBlock.at(static_cast<std::size_t>(version));
    const int raw_codewords = raw_data_modules(version) / 8;
    const int num_short = num_blocks - (raw_codewords % num_blocks);
    const int short_len = raw_codewords / num_blocks;
    const auto div = rs_divisor(ecc_len);
    std::vector<std::vector<std::uint8_t>> blocks;
    for (int i = 0, k = 0; i < num_blocks; ++i) {
        const int len = (short_len - ecc_len) + (i < num_short ? 0 : 1);
        std::vector<std::uint8_t> block(data.begin() + k, data.begin() + k + len);
        k += len;
        const auto ecc = rs_remainder(block, div);
        if (i < num_short) block.push_back(0); /* the short blocks' padding byte sits before the ECC */
        block.insert(block.end(), ecc.begin(), ecc.end());
        blocks.push_back(std::move(block));
    }
    std::vector<std::uint8_t> all;
    const auto short_pad_index = static_cast<std::size_t>(short_len - ecc_len);
    for (std::size_t i = 0; i < blocks.front().size(); ++i) {
        for (std::size_t j = 0; j < blocks.size(); ++j) {
            /* Skip the padding byte of a short block: it is not part of the codeword stream. */
            if (i == short_pad_index && std::cmp_less(j, num_short)) continue;
            all.push_back(blocks.at(j).at(i));
        }
    }

    /* Every codeword bit must land in a free module: the function patterns leave exactly raw_data_modules/8
       bytes of room, so a count short of that means a pattern went unmarked and was overwritten — a symbol
       that would scan wrong. Refuse it; the caller prints the plain link instead of a QR that lies. */
    /* ponytail: the standard's remainder bits are left light — write them if the check counts every module. */
    if (place_codewords(g, all) != static_cast<int>(all.size()) * 8) return {};

    int best_mask = 0;
    int best_score = std::numeric_limits<int>::max();
    for (int mask = 0; mask < 8; ++mask) {
        g.apply_mask(mask);
        draw_format(g, mask);
        const int score = penalty_score(g);
        if (score < best_score) {
            best_score = score;
            best_mask = mask;
        }
        g.apply_mask(mask); /* undo */
    }
    g.apply_mask(best_mask);
    draw_format(g, best_mask);

    QrCode code;
    code.size = size;
    code.modules = std::move(g).take_modules();
    return code;
}

} // namespace

QrCode encode_qr(std::string_view text) {
    if (text.size() > kMaxBytes) return {};
    int version = kMinVersion;
    for (;; ++version) {
        if (version > kMaxVersion) return {};
        const int capacity_bits = data_codewords(version) * 8;
        const int needed = 4 + char_count_bits(version) + (static_cast<int>(text.size()) * 8);
        if (needed <= capacity_bits) break;
    }
    const auto data = encode_segments(text, version);
    return build(data, version);
}

std::string render_qr(const QrCode& code) {
    if (code.size == 0) return {};
    /* Two modules share one character (top/bottom half block), so each output line is a row pair. The size is
       always odd: the last row pair has no bottom half and falls back to the upper-half block alone. */
    std::string out;
    const int size = code.size;
    const std::size_t cols = static_cast<std::size_t>(size) + 2; /* one light column either side */
    out.reserve((static_cast<std::size_t>(size) + 3) * (cols + 1));
    const auto dark = [&](int x, int y) {
        return x >= 0 && x < size && y >= 0 && y < size &&
               code.modules.at((static_cast<std::size_t>(y) * static_cast<std::size_t>(size)) +
                               static_cast<std::size_t>(x));
    };
    out.append(cols, ' ').push_back('\n'); /* light top row */
    for (int y = -1; y < size; y += 2) {
        out.push_back(' ');
        for (int x = 0; x < size; ++x) {
            const bool top = dark(x, y);
            const bool bottom = dark(x, y + 1);
            if (top && bottom)
                out.append("█");
            else if (top)
                out.append("▀");
            else if (bottom)
                out.append("▄");
            else
                out.push_back(' ');
        }
        out.append(" \n"); /* the right-hand quiet column */
    }
    out.append(cols, ' ').push_back('\n'); /* light bottom row */
    return out;
}

} // namespace aw::smlq_sfw::qr
