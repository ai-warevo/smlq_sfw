/** @file terminal_echo.hpp ScopedEchoOff */

#ifndef PLATFORM_TERMINAL_ECHO_HPP
#define PLATFORM_TERMINAL_ECHO_HPP

#include <memory>

namespace aw::smlq_sfw::platform {

/** Turns terminal echo off for its lifetime when `disable` is set and standard input is a terminal; restores
 *  the previous mode on destruction. A no-op otherwise, so piped input is left alone. */
class ScopedEchoOff {
public:
    explicit ScopedEchoOff(bool disable) noexcept;
    ~ScopedEchoOff();
    ScopedEchoOff(const ScopedEchoOff&) = delete;
    ScopedEchoOff& operator=(const ScopedEchoOff&) = delete;

private:
    struct State;
    std::unique_ptr<State> state_;
};

} // namespace aw::smlq_sfw::platform

#endif // PLATFORM_TERMINAL_ECHO_HPP
