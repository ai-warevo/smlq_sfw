/** @file signals.hpp SignalStopSource, on_signal and describe — private to app/src/wiring/. The production signal
    adapter: the handler is a plain function pointer, so the run that owns the stop source publishes the one atomic
    it writes through a process-wide slot. */

#ifndef APP_SRC_WIRING_SIGNALS_HPP
#define APP_SRC_WIRING_SIGNALS_HPP

#include "app/runtime.hpp"

#include <atomic>
#include <exception>
#include <string>

namespace aw::smlq_sfw::app::wiring {

/* The production stop source: the host's request and the signal number both live in this object, so a run starts
   from "no signal" without clearing process state and cannot read the previous run's. Only the active run's slot is
   installed, and only while its handlers are installed. */
class SignalStopSource final : public StopSource {
public:
    SignalStopSource() noexcept;
    ~SignalStopSource() override;
    SignalStopSource(const SignalStopSource&) = delete;
    SignalStopSource& operator=(const SignalStopSource&) = delete;

    [[nodiscard]] bool stop_requested() const noexcept override;
    void request_stop() noexcept override;
    [[nodiscard]] int signal_number() const noexcept override;

private:
    std::atomic<bool> requested_{false};
    std::atomic<int> signal_number_{0};
};

/* The installed handler: SIGINT/SIGTERM store the number in the active run's slot. Only lock-free plain atomics,
   which is the only thing a handler may touch — it runs on the signal stack, where allocating, locking or logging is
   undefined behaviour. */
void on_signal(int sig) noexcept;

/* A human sentence for an exception_ptr, for the bus error handler and the start guard. */
[[nodiscard]] std::string describe(const std::exception_ptr& ep);

} // namespace aw::smlq_sfw::app::wiring

#endif // APP_SRC_WIRING_SIGNALS_HPP
