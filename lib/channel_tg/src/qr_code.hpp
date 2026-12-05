#ifndef CHANNEL_TG_SRC_QR_CODE_HPP // NOLINT(llvm-header-guard)
#define CHANNEL_TG_SRC_QR_CODE_HPP
/* Private to channel_tg; hand-written guard because llvm-header-guard only derives guards from include/ paths. */

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace aw::smlq_sfw::channel_tg {

/* A QR Code as a square module grid: modules[y * size + x] is true for a dark module. */
struct QrCode {
    int size = 0;
    std::vector<bool> modules;
};

/* Encodes `text` as a QR Code (byte mode, error-correction level M, versions 1-10), choosing the smallest version
 * that fits and the mask with the lowest penalty score, as the standard requires. Returns an empty code when the
 * text does not fit any supported version (more than 213 bytes). */
[[nodiscard]] QrCode encode_qr(std::string_view text);

/* The code as text for a terminal: two modules per character through the Unicode half blocks, so a 21-module
 * code is 21 lines of 21 characters and stays square in any monospaced font. Dark modules are drawn, light ones
 * are spaces; a one-module light quiet zone surrounds the code, the minimum a scanner needs. */
[[nodiscard]] std::string render_qr(const QrCode& code);

/* The operator's QR: prints the [AUTH] banner, the rendered code and the plain link under it to stderr — the
 * operator's channel, never the log, because the link is a bearer credential. Returns 0 when a QR was drawn,
 * 1 when only the link could be printed (it does not fit any QR version this encoder supports). */
int print_login_qr(const std::string& link);

} // namespace aw::smlq_sfw::channel_tg

#endif // CHANNEL_TG_SRC_QR_CODE_HPP
