/** @file echo_delay.hpp EchoDelayPolicy, NaturalEchoDelay, sleep_fn */

#ifndef BRAIN_ECHO_DELAY_HPP
#define BRAIN_ECHO_DELAY_HPP

#include <aw/tpl/threading/cancellation_token.hpp>
#include <aw/tpl/threading/tasks/async_sleep.hpp>
#include <aw/tpl/threading/tasks/detail/cancelable_sleep_awaiter.hpp>

#include <chrono>
#include <cstdint>
#include <functional>
#include <mutex>
#include <random>

namespace aw::smlq_sfw::brain {

/** How long the echo waits before replying. Injected so tests use a zero delay and the documented range is a
 *  tested contract rather than a magic number inside the handler. */
class EchoDelayPolicy {
public:
    virtual ~EchoDelayPolicy() = default;
    [[nodiscard]] virtual std::chrono::milliseconds pick() = 0;
};

/* Production policy: uniformly in [min, max], 1.5–3.0 s by default — a tested contract (test_echo.cpp: "the production
   delay policy stays inside the documented range"). One engine for the whole
   process, guarded by a mutex: echo tasks run concurrently on the pool and std::mt19937 is not thread-safe. */
class NaturalEchoDelay final : public EchoDelayPolicy {
public:
    explicit NaturalEchoDelay(std::chrono::milliseconds min = std::chrono::milliseconds{1500},
                              std::chrono::milliseconds max = std::chrono::milliseconds{3000})
        : dist_(min.count(), max.count()) {}

    [[nodiscard]] std::chrono::milliseconds pick() override {
        std::scoped_lock lock(mutex_);
        return std::chrono::milliseconds(dist_(gen_));
    }

private:
    std::mutex mutex_;
    std::mt19937_64 gen_{std::random_device{}()};
    std::uniform_int_distribution<std::int64_t> dist_;
};

/* The sleeper echo tasks co_await. Production is aw::tpl's async_sleep; a fake returns an already-ready awaiter
   (a zero duration never suspends), which is what makes the unit tests instantaneous and deterministic. */
using sleep_fn = std::function<aw::tpl::threading::tasks::detail::CancelableSleepAwaiter(
    std::chrono::milliseconds, aw::tpl::threading::CancellationToken)>;

} // namespace aw::smlq_sfw::brain

#endif // BRAIN_ECHO_DELAY_HPP
