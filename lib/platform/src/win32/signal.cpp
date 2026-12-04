#include "platform/signal.hpp"

#include <csignal>

namespace aw::smlq_sfw::platform {

struct ScopedSignalHandlers::State {
    sig_t old_int = SIG_DFL;
    sig_t old_term = SIG_DFL;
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
