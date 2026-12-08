/** @file signal.cpp The POSIX half of ScopedSignalHandlers: sigaction installs the handler for SIGINT and SIGTERM,
    and the destructor restores both saved actions. */

#include "platform/signal.hpp"

#include <csignal>
/* sigaction is POSIX; <csignal> does not declare it, so the C header is the only spelling. */
#include <signal.h> // NOLINT(hicpp-deprecated-headers,modernize-deprecated-headers)

namespace aw::smlq_sfw::platform {

struct ScopedSignalHandlers::State {
    struct sigaction old_int{};
    struct sigaction old_term{};
};

ScopedSignalHandlers::ScopedSignalHandlers(SignalHandler handler)
    : state_(std::make_unique<State>()) {
    struct sigaction action{};
    action.sa_handler = handler;
    sigemptyset(&action.sa_mask);
    action.sa_flags = static_cast<int>(SA_RESETHAND);
    sigaction(SIGINT, &action, &state_->old_int);
    sigaction(SIGTERM, &action, &state_->old_term);
}

ScopedSignalHandlers::~ScopedSignalHandlers() {
    sigaction(SIGINT, &state_->old_int, nullptr);
    sigaction(SIGTERM, &state_->old_term, nullptr);
}

void reset_signal_handlers_to_default() noexcept {
    struct sigaction action{};
    action.sa_handler = SIG_DFL;
    sigemptyset(&action.sa_mask);
    sigaction(SIGINT, &action, nullptr);
    sigaction(SIGTERM, &action, nullptr);
}

} // namespace aw::smlq_sfw::platform
