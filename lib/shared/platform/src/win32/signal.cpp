/** @file signal.cpp The Win32 half of ScopedSignalHandlers: std::signal installs the handler for SIGINT and
    SIGTERM and the destructor restores both saved handlers. */

#include "platform/signal.hpp"

#include <csignal>

namespace aw::smlq_sfw::platform {

namespace {
/* std::signal's return type, spelled portably: `sig_t` is a glibc extension that MSVC's <csignal> lacks. */
using SavedHandler = void (*)(int);
} // namespace

struct ScopedSignalHandlers::State {
    SavedHandler old_int = SIG_DFL;
    SavedHandler old_term = SIG_DFL;
};

ScopedSignalHandlers::ScopedSignalHandlers(SignalHandler handler)
    : state_(std::make_unique<State>()) {
    /* The Win32 C runtime offers no SA_RESETHAND: the handler stays installed, and the caller's shutdown
     * path is what terminates the process. */
    state_->old_int = std::signal(SIGINT, handler);
    state_->old_term = std::signal(SIGTERM, handler);
}

ScopedSignalHandlers::~ScopedSignalHandlers() {
    std::signal(SIGINT, state_->old_int);
    std::signal(SIGTERM, state_->old_term);
}

void reset_signal_handlers_to_default() noexcept {
    std::signal(SIGINT, SIG_DFL);
    std::signal(SIGTERM, SIG_DFL);
}

} // namespace aw::smlq_sfw::platform
