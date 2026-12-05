#ifndef BRAIN_HANDLER_HPP
#define BRAIN_HANDLER_HPP

/* The extension point of the domain: a feature is a Handler<T> the composition root adds to the Orchestrator. */

#include "core/events/channel.hpp"
#include "core/events/messaging.hpp"

#include <aw/tpl/operation_canceled_exception.hpp>
#include <aw/tpl/threading/cancellation_token.hpp>
#include <aw/tpl/threading/cancellation_token_source.hpp>
#include <aw/tpl/threading/tasks/spawn.hpp>
#include <aw/tpl/threading/tasks/task.hpp>
#include <aw/tpl/threading/tasks/task_group.hpp>
#include <aw/tobus/event_bus.hpp>
#include <aw/tobus/subscription.hpp>
#include "telemetry/logger.hpp"

#include <atomic>
#include <chrono>
#include <exception>
#include <memory>
#include <optional>
#include <utility>

namespace aw::smlq_sfw::brain {

/* Steady clock for the processing-time observation; an empty function means the real steady clock. A handler seam
   (a test's hand-advanced clock), so it lives with the handlers, not with the orchestrator. */
using steady_clock_fn = std::function<std::chrono::steady_clock::time_point()>;

/* One bus message, handled. A handler is the whole of a feature's reaction to one kind of message and nothing
   else: no subscription bookkeeping, no task spawning, no try/catch — HandlerRunner does those, once, for every
   handler. The body is the business rule. It receives the runner's cancellation token so a handler that awaits
   something can refuse to publish a result once shutdown began; a co_await on an injected sleeper throws
   OperationCanceledException on cancel, which the runner treats as the normal shutdown path, not a failure.
   The message is by value on purpose: the coroutine runs after the bus's delivery frame is gone, so it must own
   a copy — a reference here read a reused frame under contention (crossed replies in the 1000-message test). */
template <class T>
class Handler {
    static_assert(core::events::HasTraceFirst<T>, "a handler's message starts with trace_id");

public:
    virtual ~Handler() = default;
    [[nodiscard]] virtual aw::tpl::threading::tasks::Task<void>
    handle(T message, aw::tpl::threading::CancellationToken cancel) = 0;
};

/* Erased base so the orchestrator can own a mixed set of handlers and start/stop them uniformly. */
class HandlerBase {
public:
    virtual ~HandlerBase() = default;
    /* Subscribes on the bus. Idempotent: a second call is a no-op, so start() after stop() is the orchestrator's
       decision, never a double subscription. */
    virtual void start() = 0;
    /* Unsubscribes, lets deliveries already in flight finish, and cancels what they spawned. Returns once no
       coroutine of this handler is running. Idempotent. */
    virtual void stop() = 0;
};

/* Owns one Handler<T>'s lifecycle on the bus. Every delivery runs as a tracked task in `tasks` (so the
   orchestrator's tasks_.wait() joins them), is skipped once stopping began, has its exception routed to the log,
   and sees cancellation through `cancel`. This is the one place that knows the subscribe / co_spawn / cancel
   dance, so it is also the one place per-chat ordering (todo/024) will go. */
template <class T>
class HandlerRunner final : public HandlerBase {
public:
    HandlerRunner(std::shared_ptr<aw::tobus::IEventBus> bus, std::unique_ptr<Handler<T>> handler,
                  aw::tpl::threading::CancellationTokenSource& cancel, aw::tpl::threading::tasks::TaskGroup& tasks)
        : bus_(std::move(bus)),
          handler_(std::move(handler)),
          cancel_(cancel),
          tasks_(tasks) {}

    void start() override {
        if (subscription_) return;
        subscription_ = bus_->subscribe<T>(/* NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines) */
                                           [this](T message) -> aw::tpl::threading::tasks::Task<void> {
                                               if (stopping_.load(std::memory_order_acquire)) co_return;
                                               /* The lambda's copy moves into the coroutine frame, which outlives this call. */
                                               aw::tpl::threading::tasks::co_spawn(
                                                   tasks_, handler_->handle(std::move(message), cancel_.token()),
                                                   &HandlerRunner::on_error);
                                               co_return;
                                           });
    }

    void stop() override {
        stopping_.store(true, std::memory_order_release);
        subscription_.reset();
        /* Deliveries the bus already took may still be about to call handle(): drain first, so none spawns into
           the group after the wait below has returned. Then cancel what handlers spawned and join them. */
        bus_->drain().wait();
        cancel_.cancel();
        tasks_.wait();
    }

private:
    static void on_error(std::exception_ptr ep) {
        if (!ep) return;
        try {
            std::rethrow_exception(ep);
        } catch (const aw::tpl::OperationCanceledException&) {
            /* stop() cancelled a handler mid-co_await: the normal shutdown path, not a failure. */
        } catch (const std::exception& e) {
            telemetry::Error("brain: handler failed: {}", e.what());
        } catch (...) {
            telemetry::Error("brain: handler failed: non-std exception");
        }
    }

    std::shared_ptr<aw::tobus::IEventBus> bus_;
    std::unique_ptr<Handler<T>> handler_;
    aw::tpl::threading::CancellationTokenSource& cancel_;
    aw::tpl::threading::tasks::TaskGroup& tasks_;
    std::optional<aw::tobus::Subscription> subscription_;
    std::atomic<bool> stopping_{false};
};

} // namespace aw::smlq_sfw::brain

#endif // BRAIN_HANDLER_HPP
