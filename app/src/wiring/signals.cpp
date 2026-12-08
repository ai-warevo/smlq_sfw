/** @file signals.cpp The signal slot, its handler and the exception describer behind wiring/signals.hpp. */

#include "wiring/signals.hpp"

#include <atomic>
#include <exception>
#include <string>

namespace {

/* A signal handler is a plain function pointer, so it cannot capture: the run that owns the stop source publishes
   the one atomic it writes through this slot. Both are lock-free plain atomics, which is the only thing a handler
   may touch — it runs on the signal stack, where allocating, locking or logging is undefined behaviour — and
   ThreadSanitizer sees them, unlike volatile sig_atomic_t. */
std::atomic<std::atomic<int>*> g_signal_slot{nullptr}; // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)
static_assert(std::atomic<std::atomic<int>*>::is_always_lock_free, "on_signal may only use lock-free atomics");

} // namespace

namespace aw::smlq_sfw::app::wiring {

SignalStopSource::SignalStopSource() noexcept {
    g_signal_slot.store(&signal_number_, std::memory_order_release);
}

SignalStopSource::~SignalStopSource() {
    g_signal_slot.store(nullptr, std::memory_order_release);
}

bool SignalStopSource::stop_requested() const noexcept {
    return requested_.load(std::memory_order_acquire) || signal_number_.load(std::memory_order_relaxed) != 0;
}

void SignalStopSource::request_stop() noexcept {
    requested_.store(true, std::memory_order_release);
}

int SignalStopSource::signal_number() const noexcept {
    return signal_number_.load(std::memory_order_relaxed);
}

void on_signal(int sig) noexcept {
    if (auto* slot = g_signal_slot.load(std::memory_order_relaxed)) {
        slot->store(sig, std::memory_order_relaxed);
    }
}

std::string describe(const std::exception_ptr& ep) {
    try {
        std::rethrow_exception(ep);
    } catch (const std::exception& e) {
        return e.what();
    } catch (...) {
        return "non-std exception";
    }
}

} // namespace aw::smlq_sfw::app::wiring
