/** @file clock.hpp FakeClock and LockedTraceIdSource — test support, never public */

/* Hand-written guard: llvm-header-guard only derives guards from include/ paths, which a test header does not have. */
#ifndef CHANNEL_TG_TESTS_FAKES_CLOCK_HPP
#define CHANNEL_TG_TESTS_FAKES_CLOCK_HPP

#include "core/trace_id.hpp"

#include <atomic>
#include <chrono>
#include <mutex>

namespace aw::smlq_sfw::channel_tg::testing {

/* Deterministic steady clock for the token buckets: tests advance it instead of sleeping. The receive loop reads it
   on its own thread while the test advances it, so the time is atomic. */
struct FakeClock {
    std::atomic<std::chrono::steady_clock::time_point> t{std::chrono::steady_clock::now()};
    [[nodiscard]] std::chrono::steady_clock::time_point operator()() const { return t.load(); }
    void advance(std::chrono::milliseconds d) { t.store(t.load() + d); }
};

/* The sequential source is documented as single-threaded, and a terminal event is now stamped on whichever thread
   reported it — the receive loop, or the prompt thread on a missing credential. One lock keeps the ids the tests pin
   deterministic and the shared counter race-free for TSan. */
class LockedTraceIdSource {
public:
    [[nodiscard]] core::TraceId operator()() {
        std::scoped_lock lock(m_);
        return source_();
    }

private:
    std::mutex m_;
    core::SequentialTraceIdSource source_;
};

} // namespace aw::smlq_sfw::channel_tg::testing

#endif // CHANNEL_TG_TESTS_FAKES_CLOCK_HPP
