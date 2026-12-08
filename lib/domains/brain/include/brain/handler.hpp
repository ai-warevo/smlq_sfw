/** @file handler.hpp Handler<T> (a feature's reaction to one message) + HandlerRunner<T> */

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

#include <algorithm>
#include <atomic>
#include <chrono>
#include <concepts>
#include <coroutine>
#include <deque>
#include <exception>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <utility>

namespace aw::smlq_sfw::brain {

/* Steady clock for the processing-time observation; an empty function means the real steady clock. A handler seam
    (a test's hand-advanced clock), so it lives with the handlers, not with the orchestrator. */
using steady_clock_fn = std::function<std::chrono::steady_clock::time_point()>;

/* A message the runner can line up per conversation: an id to serialise on, the message's own sequence within
    that conversation, and a trace to name a drop by. */
template <class T>
concept ChatKeyed = requires(const T& message) {
    { message.message.chat_id } -> std::convertible_to<core::ChatId>;
    { message.message.message_id } -> std::convertible_to<core::MessageId>;
    { message.trace_id } -> std::convertible_to<core::TraceId>;
};

/* What bounds a runner's work. `max_inflight` counts every message the runner holds — queued or being handled —
    across all chats: the memory a burst can cost and, in Alpha 2, the concurrent generations. `max_queue_per_chat`
    bounds one chat's backlog so a flooded conversation cannot spend the whole budget. A message that does not fit
    is dropped with its trace at Warn; the bus is one-way, so there is nobody to tell. */
struct HandlerLimits {
    std::size_t max_inflight{32};
    std::size_t max_queue_per_chat{8};
};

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

/* Owns one Handler<T>'s lifecycle on the bus and orders its work per chat. Every delivery runs as a tracked
    task in `tasks` (so the orchestrator's tasks_.wait() joins it), is skipped once stopping began, has its
    exception routed to the log, and sees cancellation through `cancel`.
 *
 * The bus runs each delivery as its own pool task and promises no ordering, so two messages a second apart would
 * race on their delays and could be answered in either order. The order is the message's own: Telegram assigns
 * message ids in sequence within a chat, and the channel publishes them in that order — the one precondition.
 * So the delivery callback inserts each message into its chat's queue sorted by id, under `mutex_`, spawning that
 * chat's drain loop if none is running. Workers race for the mutex, so the burst can reach the queue in any order
 * and the loop can be spawned by the burst's first message: the loop therefore first awaits the bus's drain(),
 * which completes once every delivery started before it has run its (enqueue-only) callback, and only then takes
 * the lowest id. That barrier is a snapshot — it covers what was published before it, nothing later — and it is
 * enough precisely because ids are monotonic in publish order: a message published after the barrier has a higher
 * id than everything already queued, so taking the lowest now is still the chat's order. A publisher that emitted a
 * lower id after a higher one inside that window would be reordered; the channel never does. Each handle() runs
 * to completion before the next starts: strict order within a chat, concurrency across chats. The loop exits when
 * the queue empties, so an idle chat holds no coroutine. */
template <ChatKeyed T>
class HandlerRunner final : public HandlerBase {
public:
    HandlerRunner(std::shared_ptr<aw::tobus::IEventBus> bus, std::unique_ptr<Handler<T>> handler,
                  aw::tpl::threading::CancellationTokenSource& cancel, aw::tpl::threading::tasks::TaskGroup& tasks,
                  HandlerLimits limits = {})
        : bus_(std::move(bus)),
          handler_(std::move(handler)),
          cancel_(cancel),
          tasks_(tasks),
          limits_(limits) {}

    void start() override {
        if (subscription_) return;
        subscription_ = bus_->subscribe<T>(
            /* NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines) — never suspends */
            [this](T message) -> aw::tpl::threading::tasks::Task<void> {
                if (stopping_.load(std::memory_order_acquire)) co_return;
                enqueue(std::move(message));
                co_return;
            });
    }

    void stop() override {
        stopping_.store(true, std::memory_order_release);
        subscription_.reset();
        /* Deliveries the bus already took may still be about to call the callback: drain first, so nothing is
            enqueued after the wait below has returned. Then cancel what is running and join it. */
        bus_->drain().wait();
        cancel_.cancel();
        tasks_.wait();
    }

private:
    /* The delivery path, on a pool worker. Returns before any handler runs; the bus's drain() therefore waits
        only for this, never for a handler. The queue is kept sorted by the message's own id — Telegram assigns
        them in order within a chat and the channel publishes in that order — because workers race for `mutex_`
        and a burst can arrive in any order. A message that does not fit is logged outside the lock: a log line
        under `mutex_` would serialise every delivery in the process. */
    void enqueue(T message) {
        const auto chat_id = message.message.chat_id;
        const auto trace_id = message.trace_id;
        const char* drop = nullptr;
        bool spawn = false;
        {
            std::scoped_lock lock(mutex_);
            auto& queue = queues_[chat_id];
            if (inflight_ >= limits_.max_inflight) {
                drop = "process-wide limit";
            } else if (queue.size() >= limits_.max_queue_per_chat) {
                drop = "per-chat backlog limit";
            } else {
                spawn = running_.insert(chat_id).second;
                queue.insert(std::ranges::lower_bound(queue, message.message.message_id, {},
                                                      [](const T& m) { return m.message.message_id; }),
                             std::move(message));
                ++inflight_;
            }
        }
        if (drop != nullptr) {
            telemetry::Warn("brain: message dropped trace_id={} chat_id={} — {}", trace_id, chat_id, drop);
            return;
        }
        if (spawn) {
            aw::tpl::threading::tasks::co_spawn(tasks_, drain_chat(chat_id), &HandlerRunner::on_error);
        }
    }

    /* One chat's queue in message-id order, until it is empty. The barrier comes first: without it, a loop
        spawned by the burst's last message would take it at once, sorted or not. A message stays counted in
        `inflight_` until its handle() returned: the cap bounds work in progress, not just the backlog. */
    aw::tpl::threading::tasks::Task<void> drain_chat(core::ChatId chat_id) {
        /* The barrier: drain() completes once every delivery the bus started before now has run its callback, and
            this runner's callback does nothing but enqueue. So after it, every message published so far is in the
            sorted queue whichever worker won the lock, and the lowest id can be taken. It is awaited, not
            waited: a pool worker is never blocked, and stop()'s own drain() sees the same condition. */
        co_await bus_->drain();
        while (true) {
            std::optional<T> next;
            {
                std::scoped_lock lock(mutex_);
                if (queues_[chat_id].empty()) {
                    queues_.erase(chat_id);
                    running_.erase(chat_id);
                    co_return;
                }
                next.emplace(std::move(queues_[chat_id].front()));
                queues_[chat_id].pop_front();
            }
            try {
                co_await handler_->handle(std::move(*next), cancel_.token());
            } catch (const aw::tpl::OperationCanceledException&) {
                /* stop() cancelled this handler: the normal shutdown path. Release the running message's count and
                    the backlog, then leave. */
                release(chat_id, 1);
                co_return;
            } catch (...) {
                on_error(std::current_exception());
                /* One bad message must not wedge the chat: report it and go on with the next. */
            }
            std::scoped_lock lock(mutex_);
            --inflight_;
        }
    }

    /* Forgets a chat: its queued messages and `running` more (the one that was being handled) leave the budget. */
    void release(core::ChatId chat_id, std::size_t running) {
        std::scoped_lock lock(mutex_);
        if (auto it = queues_.find(chat_id); it != queues_.end()) {
            inflight_ -= it->second.size() + running;
            queues_.erase(it);
        } else {
            inflight_ -= running;
        }
        running_.erase(chat_id);
    }

    static void on_error(std::exception_ptr ep) {
        if (!ep) return;
        try {
            std::rethrow_exception(ep);
        } catch (const aw::tpl::OperationCanceledException&) {
            /* stop() cancelled a handler mid-co_await: the normal shutdown path, not a failure. */
            telemetry::Trace("brain: handler cancelled by stop()");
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
    HandlerLimits limits_;
    std::optional<aw::tobus::Subscription> subscription_;
    std::atomic<bool> stopping_{false};
    /* Guards queues_, running_ and inflight_, which change together. Never held across a co_await. */
    std::mutex mutex_;
    std::map<core::ChatId, std::deque<T>> queues_;
    std::set<core::ChatId> running_;
    std::size_t inflight_ = 0;
};

} // namespace aw::smlq_sfw::brain

#endif // BRAIN_HANDLER_HPP
