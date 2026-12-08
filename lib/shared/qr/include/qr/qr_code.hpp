/** @file qr_code.hpp encode_qr (byte mode, level M, v1-10), render_qr (Unicode half blocks) */

#ifndef QR_QR_CODE_HPP
#define QR_QR_CODE_HPP

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace aw::smlq_sfw::qr {

/* A QR Code as a square module grid: modules[y * size + x] is true for a dark module. */
struct QrCode {
    int size = 0;
    std::vector<bool> modules;
};

/* Encodes `text` as a QR Code (byte mode, error-correction level M, versions 1-10), choosing the smallest version
 * that fits and the mask with the lowest penalty score, as the standard requires. Returns an empty code when the
 * text does not fit any supported version (more than 213 bytes). Any byte value is carried as is: callers encode
 * their own text, this encoder does not transcode. */
[[nodiscard]] QrCode encode_qr(std::string_view text);

/* The code as text for a terminal: two modules per character through the Unicode half blocks, so a 21-module
 * code is 21 lines of 21 characters and stays square in any monospaced font. Dark modules are drawn, light ones
 * are spaces; a one-module light quiet zone surrounds the code, the minimum a scanner needs. Empty for an empty
 * code. */
[[nodiscard]] std::string render_qr(const QrCode& code);

} // namespace aw::smlq_sfw::qr

#endif // QR_QR_CODE_HPP
