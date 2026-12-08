/** @file qr_grid.cpp The module grid: the standard's function patterns, the zigzag codeword placement, the mask
    patterns and the four penalties that pick the mask. */

#include "qr_grid.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <vector>

namespace aw::smlq_sfw::qr {

Grid::Grid(int version)
    : size_((version * 4) + 17),
      modules_(static_cast<std::size_t>(size_ * size_)),
      is_function_(static_cast<std::size_t>(size_ * size_)) {}

bool Grid::module(int x, int y) const {
    return modules_.at(index(x, y));
}

bool Grid::is_function(int x, int y) const {
    return is_function_.at(index(x, y));
}

void Grid::set_function(int x, int y, bool dark) {
    modules_.at(index(x, y)) = dark;
    is_function_.at(index(x, y)) = true;
}

void Grid::set_data(int x, int y, bool dark) {
    modules_.at(index(x, y)) = dark;
}

void Grid::apply_mask(int mask) {
    for (int y = 0; y < size_; ++y) {
        for (int x = 0; x < size_; ++x) {
            if (is_function_.at(index(x, y))) continue;
            const bool dark = modules_.at(index(x, y));
            modules_.at(index(x, y)) = dark != mask_bit(mask, x, y);
        }
    }
}

std::size_t Grid::index(int x, int y) const {
    return static_cast<std::size_t>(y * size_) + static_cast<std::size_t>(x);
}

bool Grid::mask_bit(int mask, int x, int y) {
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

namespace {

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

/* The timing patterns: row 6 and column 6 alternate dark and light between the finders. They are drawn, not left to
   the codewords, and marked as function modules so the zigzag skips them. */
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

} // namespace

void draw_function_patterns(Grid& g, int version) {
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
}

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

int place_codewords(Grid& g, std::span<const std::uint8_t> data) {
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

} // namespace aw::smlq_sfw::qr
