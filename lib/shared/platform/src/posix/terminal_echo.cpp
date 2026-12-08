/** @file terminal_echo.cpp The POSIX half of ScopedEchoOff: tcgetattr/tcsetattr clear ECHO for the object's
    lifetime when stdin is a terminal, so a login credential never appears on screen. */

#include "platform/terminal_echo.hpp"

#include <memory>
#include <termios.h>
#include <unistd.h>

namespace aw::smlq_sfw::platform {

struct ScopedEchoOff::State {
    termios saved{};
};

ScopedEchoOff::ScopedEchoOff(bool disable) noexcept {
    if (disable && isatty(STDIN_FILENO) != 0) {
        auto state = std::make_unique<State>();
        if (tcgetattr(STDIN_FILENO, &state->saved) != 0) return;
        auto quiet = state->saved;
        quiet.c_lflag &= static_cast<tcflag_t>(~ECHO);
        if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &quiet) != 0) return;
        state_ = std::move(state);
    }
}

ScopedEchoOff::~ScopedEchoOff() {
    if (state_ == nullptr) return;
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &state_->saved);
}

} // namespace aw::smlq_sfw::platform
