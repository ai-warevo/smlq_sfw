/** @file handler.hpp Handler<T> (a feature's reaction to one message) + HandlerRunner<T> */

#ifndef BRAIN_HANDLER_HPP
#define BRAIN_HANDLER_HPP

/* The extension point of the domain: a feature is a Handler<T> the composition root adds to the Orchestrator. */

#include "core/events/channel.hpp"
#include "core/events/messaging.hpp"
#include "core/telemetry/itelemetry.hpp"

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
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>

namespace aw::smlq_sfw::brain {

/* Steady clock for the processing-time observation; an empty function means the real steady clock. A handler seam
    (a test's hand-advanced clock), so it lives with the handlers, not with the orchestrator. */
using steady_clock_fn = std::function<std::chrono::steady_clock::time_point()>;

/* A message the runner can line up per conversation. Two shapes carry the three things it needs: an inbound event,
   whose message holds the chat and the id that orders it, and a proactive intent, which has no message at all and
   numbers its occurrences itself — the runner infers nothing from either, it just needs the pair. */
template <class T>
concept MessageKeyed = requires(const T& message) {
    { message.message.chat_id } -> std::convertible_to<core::ChatId>;
    { message.message.message_id } -> std::convertible_to<core::MessageId>;
    { message.trace_id } -> std::convertible_to<core::TraceId>;
};

template <class T>
concept IntentKeyed = requires(const T& message) {
    { message.chat_id } -> std::convertible_to<core::ChatId>;
    { message.sequence } -> std::convertible_to<core::MessageId>;
    { message.trace_id } -> std::convertible_to<core::TraceId>;
};

template <class T>
concept ChatKeyed = MessageKeyed<T> || IntentKeyed<T>;

/* What the runner orders by: the chat a message belongs to and the id that places it inside that chat. One occurrence
   of a proactive intent is its own place (`sequence`), since no message id exists to be one. */
struct MessageKey {
    core::ChatId chat_id{};
    core::MessageId sequence{};
};

/* What the runner batches by: one conversation and one kind of work in it. Two messages join a batch only when both
   match, so an inbound burst and a proactive turn of one chat are two batches and never one turn; a handler with one
   kind of message leaves `kind` at 0 and keeps the one-entry-per-chat rule the lane always had. */
struct BatchKey {
    core::ChatId chat_id{};
    std::uint8_t kind{0};

    friend constexpr bool operator==(const BatchKey&, const BatchKey&) noexcept = default;
};

template <ChatKeyed T>
[[nodiscard]] constexpr MessageKey key_of(const T& message) noexcept {
    if constexpr (MessageKeyed<T>)
        return MessageKey{message.message.chat_id, message.message.message_id};
    else
        return MessageKey{message.chat_id, message.sequence};
}

/* What bounds a runner's work. `max_inflight` counts every message the runner holds — waiting in a batch or being
    handled — across all chats: the memory a burst can cost. `max_waiting_chats` bounds how many batches may wait for
    the lane at once; the husband's own batch is admitted over it, so a contact's flood never costs him his place. A
    message that does not fit is dropped with its trace at Warn; the bus is one-way, so there is nobody to tell. */
struct HandlerLimits {
    std::size_t max_inflight{32};
    std::size_t max_waiting_chats{16};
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

    /* One chat's waiting batch, in message_id order, handed over once: the runner's entry point. The default is the
       one-message rule applied to each message in turn; a handler that answers the burst as a whole overrides it.
       Exceptions and cancellation propagate to the runner, which owns them. */
    [[nodiscard]] virtual aw::tpl::threading::tasks::Task<void>
    handle_batch(std::deque<T> batch, aw::tpl::threading::CancellationToken cancel) {
        while (!batch.empty()) {
            T message = std::move(batch.front());
            batch.pop_front();
            co_await handle(std::move(message), cancel);
        }
    }
};

/* Erased base so the orchestrator can own a mixed set of handlers and start/stop them uniformly. */
class HandlerBase {
public:
    virtual ~HandlerBase() = default;
    /* Subscribes on the bus. Idempotent while running; a runner whose stop() already ran refuses a later start()
        with an Error instead of resubscribing, because its cancellation is spent and every delivery would be
        dropped silently. Idempotence is what makes the orchestrator's own start()/stop() safe to repeat. */
    virtual void start() = 0;
    /* Unsubscribes, lets deliveries already in flight finish, and cancels what they spawned. Returns once no
        coroutine of this handler is running. Idempotent, and terminal: a stopped runner is never started again. */
    virtual void stop() = 0;
};

/* Owns one Handler<T>'s lifecycle on the bus and answers its messages one conversation at a time. Every delivery
 * runs as a tracked task in `tasks` (so the orchestrator's tasks_.wait() joins it), is skipped once stopping began,
 * has its exception routed to the log, and sees cancellation through `cancel`.
 *
 * The bot is a companion, not a support desk: there is one attention lane. The bus runs each delivery as its own
 * pool task and promises no ordering, so the delivery callback only queues — one batch per `BatchKey`, its messages
 * sorted by their own key (`key_of`: a message's id, an intent's sequence). The key is the chat by default and the
 * chat and the kind of work when a handler receives more than one (the turn handler: an inbound burst is never one
 * batch with a proactive turn). Telegram assigns a chat's messages in sequence and the channel publishes them in that
 * order, and an engine numbers its intents as it publishes them: monotonic keys in publish order are the one
 * precondition. One `drain_lane()` coroutine, spawned by the enqueue that finds the lane idle, then takes batch after
 * batch: one `handle_batch()` per batch, at most one at a time across all chats and kinds, and a message from another
 * chat waits for it. Nothing preempts a running reply.
 *
 * Between batches the lane reads two tiers off the queue, FIFO within each: the batches whose message is the
 * husband's go before any other chat's (the predicate is injected by `create_orchestrator`; the runner infers
 * nothing from ids). The lane starts by awaiting the bus's `drain()`, which completes once every delivery started
 * before it has run its (enqueue-only) callback, so the burst published so far is queued before the first batch is
 * taken. That barrier is a snapshot — it covers what was published before it, nothing later — and it is enough
 * precisely because keys are monotonic in publish order: a message published after the barrier has a higher key than
 * everything already in its chat's batch, so taking the batch now is still that chat's order. A publisher that
 * emitted a lower key after a higher one inside that window would be reordered; neither producer does.
 *
 * `HandlerLimits` bounds what the runner holds (RULE-BRAIN-04): `max_waiting_chats` batches wait, the husband's
 * admission exempt, and `max_inflight` counts every message. A drop is one `Warn` with its trace, one
 * `brain_messages_dropped_total{reason}` increment, and no reply to that chat. The lane exits when the queue
 * empties, so an idle runner holds no coroutine.
 *
 * stop() is terminal: it unsubscribes, drains, cancels and joins, and a later start() is refused. Whatever the lane
 * still held when it was cancelled is given back — the inflight count and the waiting gauge both return to zero, so
 * a stopped runner leaves nothing behind for the next orchestrator on the same bus. */
template <ChatKeyed T>
class HandlerRunner final : public HandlerBase {
public:
    HandlerRunner(std::shared_ptr<aw::tobus::IEventBus> bus, std::unique_ptr<Handler<T>> handler,
                  aw::tpl::threading::CancellationTokenSource& cancel, aw::tpl::threading::tasks::TaskGroup& tasks,
                  std::shared_ptr<core::ITelemetry> telemetry, HandlerLimits limits = {},
                  std::function<bool(const T&)> priority = {}, std::function<BatchKey(const T&)> batch_key = {})
        : bus_(std::move(bus)),
          handler_(std::move(handler)),
          cancel_(cancel),
          tasks_(tasks),
          telemetry_(std::move(telemetry)),
          limits_(limits),
          priority_(std::move(priority)),
          batch_key_(std::move(batch_key)) {}

    void start() override {
        /* The shared token is cancelled and `stopping_` is set for good: subscribing again would look alive while
            dropping every delivery, which is the failure this refusal turns into one line in the log. */
        if (stopping_.load(std::memory_order_acquire)) {
            telemetry::Error("brain: handler start refused — a runner's stop() is terminal, build a new one");
            return;
        }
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
        /* `CancellationToken` is a public seam, so a handler may register a callback that throws; cancel() runs them
            all and rethrows the first. The join below is what keeps a live lane out of a group the owner destroys
            right after this call, so the failure is caught here and logged rather than allowed to skip it. */
        try {
            cancel_.cancel();
        } catch (const std::exception& e) {
            telemetry::Error("brain: a cancellation callback threw: {}", e.what());
        } catch (...) {
            telemetry::Error("brain: a cancellation callback threw a non-std exception");
        }
        tasks_.wait();
    }

private:
    /* One batch's waiting queue. `priority` is the injected predicate's answer for the batch's first message,
        evaluated once at enqueue; `batch` is kept in the message's own key order. */
    struct Waiting {
        BatchKey key;
        bool priority = false;
        std::deque<T> batch;
    };

    /* The delivery path, on a pool worker. Returns before any handler runs; the bus's drain() therefore waits only
        for this, never for a handler. A message that does not fit is logged and counted outside the lock: a log
        line under `mutex_` would serialise every delivery in the process. */
    void enqueue(T message) {
        /* The batch the message joins. The default — no predicate — is the chat alone, which is one batch per
           conversation; a handler that receives more than one kind of message passes a key that names the kind too. */
        const auto key = batch_key_ ? batch_key_(message) : BatchKey{key_of(message).chat_id, 0};
        const auto chat_id = key.chat_id;
        const auto trace_id = message.trace_id;
        const bool priority = priority_ && priority_(message);
        bool dropped = false;
        core::BrainDropReason reason = core::BrainDropReason::inflight;
        std::size_t waiting_count = 0;
        bool spawn = false;
        {
            std::scoped_lock lock(mutex_);
            if (inflight_ >= limits_.max_inflight) {
                dropped = true;
                reason = core::BrainDropReason::inflight;
            } else if (auto it = find_batch(key); it != waiting_.end()) {
                /* The batch already waits: join it. No size check — the batch is bounded by max_inflight. */
                insert_ordered(it->batch, std::move(message));
                ++inflight_;
            } else if (!priority && waiting_.size() >= limits_.max_waiting_chats) {
                dropped = true;
                reason = core::BrainDropReason::lane_full;
            } else {
                waiting_.push_back(Waiting{key, priority, {}});
                waiting_.back().batch.push_back(std::move(message));
                ++inflight_;
                spawn = !lane_running_;
                lane_running_ = true;
            }
            waiting_count = waiting_.size();
        }
        if (dropped) {
            const auto* why = reason == core::BrainDropReason::inflight ? "process-wide limit" : "waiting queue full";
            telemetry::Warn("brain: message dropped trace_id={} chat_id={} — {}", trace_id, chat_id, why);
            telemetry_->brain_message_dropped(reason);
            return;
        }
        telemetry_->set_waiting_chats(waiting_count);
        if (spawn) {
            /* A spawn that throws is a failed allocation for the lane or its guard: the lane never ran, so the
                queued batch and the lane flag are given back before the failure is reported. Otherwise the runner
                would look busy forever with no lane to take the message. */
            /* ponytail: a throw inside co_spawn strands its group count — make add transactional in aw::tpl. */
            try {
                aw::tpl::threading::tasks::co_spawn(tasks_, drain_lane(), &HandlerRunner::on_error);
            } catch (...) {
                release({});
                on_error(std::current_exception());
            }
        }
    }

    /* The one lane: take a batch, handle every message of it in order and to completion, then take the next. The
        barrier comes first: without it, a lane spawned by the burst's last message would take it at once. A message
        stays counted in `inflight_` until its handle() returned: the cap bounds work in progress, not the backlog. */
    aw::tpl::threading::tasks::Task<void> drain_lane() {
        /* The barrier: drain() completes once every delivery the bus started before now has run its callback, and
            this runner's callback does nothing but enqueue. So after it, every message published so far is in its
            batch whichever worker won the lock. It is awaited, not waited: a pool worker is never blocked, and
            stop()'s own drain() sees the same condition. */
        co_await bus_->drain();
        while (true) {
            std::deque<T> batch;
            std::size_t waiting_count = 0;
            {
                std::scoped_lock lock(mutex_);
                auto it = pick();
                if (it == waiting_.end()) {
                    lane_running_ = false;
                    co_return;
                }
                batch = std::move(it->batch);
                waiting_.erase(it);
                waiting_count = waiting_.size();
            }
            telemetry_->set_waiting_chats(waiting_count);
            if (!co_await run_batch(std::move(batch))) co_return;
        }
    }

    /* One batch, handed to the handler whole, in message_id order. Returns false once stop() cancelled a handler:
        the batch and the waiting queue are released without a reply and the lane ends. */
    aw::tpl::threading::tasks::Task<bool> run_batch(std::deque<T> batch) {
        const std::size_t count = batch.size();
        try {
            co_await handler_->handle_batch(std::move(batch), cancel_.token());
        } catch (const aw::tpl::OperationCanceledException&) {
            /* The whole batch is counted in `inflight_`: stop() cancelled it, so it goes back instead of leaving
               slots spent for the rest of the runner's life. */
            release({}, /*in_hand=*/count);
            co_return false;
        } catch (...) {
            /* A failing handler must not wedge the lane: report it and go on with the next batch. */
            on_error(std::current_exception());
        }
        std::scoped_lock lock(mutex_);
        inflight_ -= count;
        co_return true;
    }

    /* The first batch whose message is the husband's, else the first that arrived. Both tiers are FIFO by arrival,
        not by chat id, and priority is read here — between batches — so it can never interrupt a running reply. */
    [[nodiscard]] std::deque<Waiting>::iterator pick() {
        for (auto it = waiting_.begin(); it != waiting_.end(); ++it)
            if (it->priority) return it;
        return waiting_.begin();
    }

    [[nodiscard]] std::deque<Waiting>::iterator find_batch(const BatchKey& key) {
        return std::ranges::find(waiting_, key, &Waiting::key);
    }

    static void insert_ordered(std::deque<T>& batch, T message) {
        batch.insert(std::ranges::lower_bound(batch, key_of(message).sequence, {},
                                              [](const T& m) { return key_of(m).sequence; }),
                     std::move(message));
    }

    /* stop() cancelled the run: forget the message in hand (`in_hand`), the rest of the current batch and every
        waiting one, and end the lane. */
    void release(std::deque<T> rest, std::size_t in_hand = 0) {
        {
            std::scoped_lock lock(mutex_);
            inflight_ -= rest.size() + in_hand;
            for (const auto& waiting : waiting_)
                inflight_ -= waiting.batch.size();
            waiting_.clear();
            lane_running_ = false;
        }
        /* Nothing waits any more, and the gauge reports the waiting queue: leaving it at its last value would keep
            a backlog that no longer exists on /metrics. Outside the lock, like every other gauge update. */
        telemetry_->set_waiting_chats(0);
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
    std::shared_ptr<core::ITelemetry> telemetry_;
    HandlerLimits limits_;
    std::function<bool(const T&)> priority_;
    /* What a batch is: absent means the chat alone, one batch per conversation (see BatchKey). */
    std::function<BatchKey(const T&)> batch_key_;
    std::optional<aw::tobus::Subscription> subscription_;
    std::atomic<bool> stopping_{false};
    /* Guards waiting_, lane_running_ and inflight_, which change together. Never held across a co_await. */
    std::mutex mutex_;
    std::deque<Waiting> waiting_;
    bool lane_running_ = false;
    std::size_t inflight_ = 0;
};

} // namespace aw::smlq_sfw::brain

#endif // BRAIN_HANDLER_HPP
