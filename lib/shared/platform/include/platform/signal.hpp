/** @file signal.hpp ScopedSignalHandlers (SIGINT/SIGTERM), reset_signal_handlers_to_default */

#ifndef PLATFORM_SIGNAL_HPP
#define PLATFORM_SIGNAL_HPP

#include <memory>

namespace aw::smlq_sfw::platform {

/* A process signal handler. It runs on the signal stack with no thread guarantees: it may only touch lock-free
 * atomics and signal-safe state, never log or allocate. */
using SignalHandler = void (*)(int) noexcept;

/** Installs `handler` for SIGINT and SIGTERM and restores the previous handlers when it goes out of scope.
 *  POSIX uses sigaction with SA_RESETHAND, so a second signal during shutdown terminates the process with the
 *  default action instead of waiting for the handler again. */
class ScopedSignalHandlers {
public:
    explicit ScopedSignalHandlers(SignalHandler handler);
    ~ScopedSignalHandlers();
    ScopedSignalHandlers(const ScopedSignalHandlers&) = delete;
    ScopedSignalHandlers& operator=(const ScopedSignalHandlers&) = delete;

private:
    struct State;
    std::unique_ptr<State> state_;
};

/* SIG_DFL for SIGINT and SIGTERM, so a signal that arrives after shutdown has begun terminates the process. */
void reset_signal_handlers_to_default() noexcept;

} // namespace aw::smlq_sfw::platform

#endif // PLATFORM_SIGNAL_HPP
