#include "qr_code.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <fmt/format.h>
#include <iostream>
#include <limits>
#include <utility>

namespace aw::smlq_sfw::channel_tg {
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

/* ----- the grid ----- */

class Grid {
public:
    explicit Grid(int version)
        : version_(version),
          size_((version * 4) + 17),
          modules_(static_cast<std::size_t>(size_ * size_)),
          is_function_(static_cast<std::size_t>(size_ * size_)) {}

    [[nodiscard]] int size() const { return size_; }
    [[nodiscard]] bool module(int x, int y) const { return modules_.at(index(x, y)); }
    [[nodiscard]] bool is_function(int x, int y) const { return is_function_.at(index(x, y)); }

    /* Draws a module of one of the standard's fixed patterns and marks it so no mask ever flips it. */
    void set_function(int x, int y, bool dark) {
        modules_.at(index(x, y)) = dark;
        is_function_.at(index(x, y)) = true;
    }
    void set_data(int x, int y, bool dark) { modules_.at(index(x, y)) = dark; }

    /* XORs every non-function module with the mask's pattern. Applying the same mask twice restores the grid. */
    void apply_mask(int mask) {
        for (int y = 0; y < size_; ++y) {
            for (int x = 0; x < size_; ++x) {
                if (is_function_.at(index(x, y))) continue;
                const bool dark = modules_.at(index(x, y));
                modules_.at(index(x, y)) = dark != mask_bit(mask, x, y);
            }
        }
    }

    /* Hands the finished grid over to the QrCode; the Grid is dead afterwards. */
    std::vector<bool>&& take_modules() && { return std::move(modules_); }

private:
    [[nodiscard]] std::size_t index(int x, int y) const {
        return static_cast<std::size_t>(y * size_) + static_cast<std::size_t>(x);
    }

    static bool mask_bit(int mask, int x, int y) {
        switch (mask) {
        case 0:
            return ((x + y) % 2) == 0;
        case 1:
            return (y % 2) == 0;
        case 2:
            return (x % 3) == 0;
        case 3:
            return ((x + y) % 3) == 0;
        case 4:
            return ((x / 3) + (y / 2)) % 2 == 0;
        case 5:
            return ((((x * y) % 2) + ((x * y) % 3)) == 0);
        case 6:
            return (((x * y) % 2) + ((x * y) % 3)) % 2 == 0;
        default:
            return (((x + y) % 2) + ((x * y) % 3)) % 2 == 0;
        }
    }

    int version_;
    int size_;
    std::vector<bool> modules_;
    std::vector<bool> is_function_;
};

/* The finder pattern is a 7x7 ring with its 1-module separator; drawn from the centre with the Chebyshev distance. */
void draw_finder(Grid& g, int x, int y) {
    for (int dy = -4; dy <= 4; ++dy) {
        for (int dx = -4; dx <= 4; ++dx) {
            const int dist = std::max(std::abs(dx), std::abs(dy));
            const int xx = x + dx;
            const int yy = y + dy;
            if (0 <= xx && xx < g.size() && 0 <= yy && yy < g.size()) g.set_function(xx, yy, dist != 2 && dist != 4);
        }
    }
}

/* The timing patterns: row 6 and column 6 alternate dark and light between the finders. They are drawn, not left
   to the codewords, and marked as function modules so the zigzag skips them. */
void draw_timing(Grid& g) {
    const int size = g.size();
    for (int i = 8; i < (size - 8); ++i) {
        const bool dark = (i % 2) == 0;
        g.set_function(i, 6, dark);
        g.set_function(6, i, dark);
    }
}

void draw_alignment(Grid& g, int x, int y) {
    for (int dy = -2; dy <= 2; ++dy)
        for (int dx = -2; dx <= 2; ++dx)
            g.set_function(x + dx, y + dy, std::max(std::abs(dx), std::abs(dy)) != 1);
}

/* The centres of the alignment patterns: 6 and size - 7 are fixed; the ones in between are spaced evenly. */
std::vector<int> alignment_positions(int version, int size) {
    if (version == 1) return {};
    const int num_align = (version / 7) + 2;
    const int step = (((version * 8) + (num_align * 3)) + 5) / ((num_align * 4) - 4) * 2;
    std::vector<int> result;
    for (int pos = size - 7; result.size() < static_cast<std::size_t>(num_align - 1); pos -= step)
        result.insert(result.begin(), pos);
    result.insert(result.begin(), 6);
    return result;
}

/* Format information: 2 bits of level (M is 0), 3 of mask, 10 of BCH check, XORed with 0x5412. Two copies, so a
 * damaged corner still leaves one readable. */
void draw_format(Grid& g, int mask) {
    const int data = (0b000 << 3) | mask; /* level M */
    int rem = data;
    for (int i = 0; i < 10; ++i)
        rem = (rem << 1) ^ ((rem >> 9) * 0x537);
    const int bits = ((data << 10) | rem) ^ 0x5412;
    const auto bit = [bits](int i) { return ((bits >> i) & 1) != 0; };
    const int size = g.size();

    for (int i = 0; i <= 5; ++i)
        g.set_function(8, i, bit(i));
    g.set_function(8, 7, bit(6));
    g.set_function(8, 8, bit(7));
    g.set_function(7, 8, bit(8));
    for (int i = 9; i < 15; ++i)
        g.set_function(14 - i, 8, bit(i));

    for (int i = 0; i < 8; ++i)
        g.set_function((size - 1) - i, 8, bit(i));
    for (int i = 8; i < 15; ++i)
        g.set_function(8, (size - 15) + i, bit(i));
    g.set_function(8, size - 8, true);
}

/* Version information (two 3x6 blocks, BCH(18,6)) exists from version 7 on. */
void draw_version(Grid& g, int version) {
    if (version < 7) return;
    int rem = version;
    for (int i = 0; i < 12; ++i)
        rem = (rem << 1) ^ ((rem >> 11) * 0x1F25);
    const int bits = (version << 12) | rem;
    for (int i = 0; i < 18; ++i) {
        const bool b = ((bits >> i) & 1) != 0;
        const int a = (g.size() - 11) + (i % 3);
        const int b_pos = i / 3;
        g.set_function(a, b_pos, b);
        g.set_function(b_pos, a, b);
    }
}

/* Places the codewords in the zigzag order the standard prescribes: two-module columns from the right, upward
 * then downward, skipping every function module. Returns the number of bits placed. */
int draw_codewords(Grid& g, std::span<const std::uint8_t> data) {
    int i = 0;
    const int size = g.size();
    const int total_bits = static_cast<int>(data.size()) * 8;
    for (int right = size - 1; right >= 1; right -= 2) {
        if (right == 6) right = 5;
        for (int vert = 0; vert < size; ++vert) {
            for (int j = 0; j < 2; ++j) {
                const int x = right - j;
                const bool upward = ((right + 1) & 2) == 0;
                const int y = upward ? (size - 1) - vert : vert;
                if (!g.is_function(x, y) && i < total_bits) {
                    g.set_data(x, y,
                               ((data.subspan(static_cast<std::size_t>(i / 8), 1).front() >> (7 - (i % 8))) & 1) != 0);
                    ++i;
                }
            }
        }
    }
    return i;
}

/* ----- mask scoring: the four penalties of ISO/IEC 18004 §8.8.2 ----- */

constexpr int kPenaltyN1 = 3;
constexpr int kPenaltyN2 = 3;
constexpr int kPenaltyN3 = 40;
constexpr int kPenaltyN4 = 10;

/* Runs of same-coloured modules, with a history of the last seven run lengths so a finder-like pattern
 * (1:1:3:1:1 with a light run of four on either side) is caught wherever it starts. */
struct RowScorer {
    bool run_color = false;
    int run_length = 0;
    std::array<int, 7> history{};

    void push(bool color, int size, int& score) {
        if (color == run_color) {
            ++run_length;
            if (run_length == 5)
                score += kPenaltyN1;
            else if (run_length > 5)
                ++score;
            return;
        }
        add_history(run_length, size);
        if (!run_color) score += count_patterns() * kPenaltyN3;
        run_color = color;
        run_length = 1;
    }
    /* The row ends with a light run of width `size`, as the quiet zone would provide. */
    void finish(int size, int& score) {
        if (run_color) {
            add_history(run_length, size);
            run_length = 0;
        }
        run_length += size;
        add_history(run_length, size);
        score += count_patterns() * kPenaltyN3;
    }

    void add_history(int current, int size) {
        if (history.at(0) == 0) current += size; /* the row starts with a light border too */
        std::copy_backward(history.cbegin(), history.cend() - 1, history.end());
        history.at(0) = current;
    }
    [[nodiscard]] int count_patterns() const {
        const int n = history.at(1);
        const bool core =
            n > 0 && history.at(2) == n && history.at(3) == (n * 3) && history.at(4) == n && history.at(5) == n;
        const int left = (core && history.at(0) >= (n * 4) && history.at(6) >= n) ? 1 : 0;
        const int right = (core && history.at(6) >= (n * 4) && history.at(0) >= n) ? 1 : 0;
        return left + right;
    }
};

int penalty_score(const Grid& g) {
    int result = 0;
    const int size = g.size();
    for (int y = 0; y < size; ++y) {
        RowScorer s;
        for (int x = 0; x < size; ++x)
            s.push(g.module(x, y), size, result);
        s.finish(size, result);
    }
    for (int x = 0; x < size; ++x) {
        RowScorer s;
        for (int y = 0; y < size; ++y)
            s.push(g.module(x, y), size, result);
        s.finish(size, result);
    }
    for (int y = 0; y < (size - 1); ++y) {
        for (int x = 0; x < (size - 1); ++x) {
            const bool c = g.module(x, y);
            if (c == g.module(x + 1, y) && c == g.module(x, y + 1) && c == g.module(x + 1, y + 1)) result += kPenaltyN2;
        }
    }
    int dark = 0;
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x)
            dark += g.module(x, y) ? 1 : 0;
    const int total = size * size;
    /* k is the smallest integer with the dark share within [45% - 5k, 55% + 5k]. */
    const int k = (((std::abs((dark * 20) - (total * 10)) + total) - 1) / total) - 1;
    return result + (k * kPenaltyN4);
}

/* ----- the whole encode, at one version: the function patterns, the data split into blocks with its ECC, the
 * interleaving, and the mask with the lowest penalty ----- */

QrCode build(std::span<const std::uint8_t> data, int version) {
    Grid g(version);
    const int size = g.size();

    draw_finder(g, 3, 3);
    draw_finder(g, size - 4, 3);
    draw_finder(g, 3, size - 4);
    draw_timing(g);
    const auto align = alignment_positions(version, size);
    for (std::size_t i = 0; i < align.size(); ++i) {
        for (std::size_t j = 0; j < align.size(); ++j) {
            /* The three finder corners carry their own pattern. */
            const bool corner =
                (i == 0 && j == 0) || (i == 0 && j == (align.size() - 1)) || (i == (align.size() - 1) && j == 0);
            if (!corner) draw_alignment(g, align.at(i), align.at(j));
        }
    }
    draw_format(g, 0); /* placeholder; the chosen mask overwrites it */
    draw_version(g, version);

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
       that would scan wrong. Refuse it; the caller prints the plain link instead of a QR that lies.
       ponytail: the modules left over past the stream are the standard's "remainder bits", left light. */
    if (draw_codewords(g, all) != static_cast<int>(all.size()) * 8) return {};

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

int print_login_qr(const std::string& link) {
    const auto code = encode_qr(link);
    std::cerr << "\n[AUTH] Scan this QR in Telegram: Settings → Devices → Link Desktop Device\n";
    if (code.size == 0) {
        std::cerr << "[AUTH] Or open: " << link << "\n\n";
        return 1;
    }
    std::cerr << render_qr(code) << "\n[AUTH] Or open: " << link << "\n\n";
    return 0;
}

} // namespace aw::smlq_sfw::channel_tg
