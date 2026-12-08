/** @file qr_grid.hpp The module grid of one version: the standard's function patterns, the zigzag codeword
    placement, the mask patterns and the penalty score that picks the mask. */

/* Private to qr. The guard is hand-written: llvm-header-guard derives guards from include/ paths, which a header
   outside include/ does not have. */
#ifndef QR_SRC_QR_GRID_HPP
#define QR_SRC_QR_GRID_HPP

#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace aw::smlq_sfw::qr {

/* The module grid of one version: everything the standard's fixed patterns do not occupy is data, and a mask flips
   data modules only. */
class Grid {
public:
    explicit Grid(int version);

    [[nodiscard]] int size() const { return size_; }
    [[nodiscard]] bool module(int x, int y) const;
    [[nodiscard]] bool is_function(int x, int y) const;

    /* Draws a module of one of the standard's fixed patterns and marks it so no mask ever flips it. */
    void set_function(int x, int y, bool dark);
    void set_data(int x, int y, bool dark);

    /* XORs every non-function module with the mask's pattern. Applying the same mask twice restores the grid. */
    void apply_mask(int mask);

    /* Hands the finished grid over to the QrCode; the Grid is dead afterwards. */
    std::vector<bool>&& take_modules() && { return std::move(modules_); }

private:
    [[nodiscard]] std::size_t index(int x, int y) const;
    static bool mask_bit(int mask, int x, int y);

    int size_;
    std::vector<bool> modules_;
    std::vector<bool> is_function_;
};

/* The finders with their separators, the timing patterns, the alignment grid (the finder corners aside), the format
   placeholder that the chosen mask overwrites and the version information. */
void draw_function_patterns(Grid& g, int version);

/* Format information: 2 bits of level (M is 0), 3 of mask, 10 of BCH check, XORed with 0x5412. Two copies, so a
 * damaged corner still leaves one readable. */
void draw_format(Grid& g, int mask);

/* Places the codewords in the zigzag order the standard prescribes: two-module columns from the right, upward
 * then downward, skipping every function module. Returns the number of bits placed. */
int place_codewords(Grid& g, std::span<const std::uint8_t> data);

/* The four penalties of ISO/IEC 18004 §8.8.2, summed into the score a mask is chosen to minimise. */
int penalty_score(const Grid& g);

} // namespace aw::smlq_sfw::qr

#endif // QR_SRC_QR_GRID_HPP
