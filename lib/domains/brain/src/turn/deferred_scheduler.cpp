/** @file deferred_scheduler.cpp DeferredTurnScheduler: the due read, the stale and old rows it drops, the one turn it
    publishes per chat and the gauge it leaves */

#include "turn/deferred_scheduler.hpp"

#include "core/events/turn.hpp"
#include "core/telemetry/itelemetry.hpp"

#include "telemetry/logger.hpp"

#include <aw/tpl/operation_canceled_exception.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <optional>
#include <utility>

namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::brain {

namespace {

/* One stored row's message as the burst the turn answers: the store's own fields, so the reply answers what he actually
   sent, at the time he sent it, and the batch's last message is the one the reply answers. The trace is the resumed
   turn's own, never the one the gate stored — that trace's turn is over. */
core::events::TurnRequestEvent request_for(const core::TraceId& trace, const std::vector<core::DeferredTurn>& rows) {
    core::events::TurnRequestEvent request;
    request.trace_id = trace;
    request.chat_id = rows.back().chat_id;
    request.sequence = rows.back().message_id;
    request.trigger = core::events::TurnTrigger::deferred;
    request.messages.reserve(rows.size());
    for (const auto& row : rows) {
        request.messages.push_back(core::channel::IncomingMessage{row.chat_id, row.message_id, row.sender_user_id,
                                                                  row.received_at, row.text, std::nullopt});
    }
    return request;
}

/* Whether `latest` was said after the stored row: the store's order key first, then the message id for two messages of
   one second — the two fields the conversation's own queries order by. */
bool said_after(const core::MemoryMessage& latest, const core::DeferredTurn& row) noexcept {
    if (latest.created_at != row.received_at) return latest.created_at > row.received_at;
    return latest.message_id > row.message_id;
}

std::int64_t unix_seconds(core::Timestamp value) {
    return std::chrono::duration_cast<std::chrono::seconds>(value.time_since_epoch()).count();
}

} // namespace

DeferredTurnScheduler::DeferredTurnScheduler(std::shared_ptr<aw::tobus::IEventBus> bus,
                                             std::shared_ptr<core::IDeferredTurnStore> deferred,
                                             std::shared_ptr<core::IMemoryStore> memory,
                                             std::shared_ptr<core::ITelemetry> telemetry, core::PresenceConfig presence,
                                             wall_clock_fn now, std::function<core::TraceId()> trace_id, sleep_fn sleep)
    : bus_(std::move(bus)),
      deferred_(std::move(deferred)),
      memory_(std::move(memory)),
      telemetry_(std::move(telemetry)),
      presence_(presence),
      now_(std::move(now)),
      trace_id_(std::move(trace_id)),
      sleep_(std::move(sleep)) {}

aw::tpl::threading::tasks::Task<void> DeferredTurnScheduler::run(aw::tpl::threading::CancellationToken cancel) {
    while (true) {
        /* The read comes first, unlike the proactive tick: a restart must resume what the previous process left in the
           queue, and there is nothing to wait for to know it. */
        co_await tick(trace_id_(), now_());
        if (cancel.is_cancellation_requested()) co_return;
        try {
            co_await sleep_(kDeferredTick, cancel);
        } catch (const aw::tpl::OperationCanceledException&) {
            co_return;
        }
    }
}

aw::tpl::threading::tasks::Task<void> DeferredTurnScheduler::tick(core::TraceId trace,
                                                                  std::chrono::system_clock::time_point now) {
    auto due = co_await deferred_->due(trace, std::chrono::time_point_cast<core::Timestamp::duration>(now));
    if (!due) {
        tel::Warn("deferred: due read failed trace_id={} code={} — the queue waits for the next tick", trace,
                  due.error().code_name());
        telemetry_->turn_deferred(core::DeferredStatus::failed);
        co_return;
    }
    /* The rows arrive grouped by chat, a chat's in the order they were said: one turn per chat, and the batch is the
       run of equal chat ids. */
    std::size_t start = 0;
    while (start < due->size()) {
        std::size_t end = start + 1;
        while (end < due->size() && due->at(end).chat_id == due->at(start).chat_id)
            ++end;
        std::vector<core::DeferredTurn> rows(due->begin() + static_cast<std::ptrdiff_t>(start),
                                             due->begin() + static_cast<std::ptrdiff_t>(end));
        co_await resume_chat(trace, std::move(rows), now);
        start = end;
    }
    co_await report_pending(trace);
}

aw::tpl::threading::tasks::Task<void> DeferredTurnScheduler::resume_chat(core::TraceId tick_trace,
                                                                         std::vector<core::DeferredTurn> rows,
                                                                         std::chrono::system_clock::time_point now) {
    const auto chat_id = rows.front().chat_id;
    auto newest = co_await memory_->recent(tick_trace, chat_id, 1);
    if (!newest) {
        /* Without the chat's newest message a due row cannot be told from one a later message made stale, and
           guessing "resume" is how a turn is answered twice. The rows stay for the next pass. */
        tel::Warn("deferred: newest message unreadable trace_id={} chat_id={} code={} — the queue waits for the next "
                  "tick",
                  tick_trace, chat_id, newest.error().code_name());
        telemetry_->turn_deferred(core::DeferredStatus::failed);
        co_return;
    }
    const std::optional<core::MemoryMessage> latest =
        newest->empty() ? std::optional<core::MemoryMessage>{} : std::optional<core::MemoryMessage>{newest->front()};
    /* The batch's own newest message is not what makes it stale: a sleeping burst of three is one turn, and the three
       rows are all newer than nothing else of his. */
    const bool latest_is_queued = latest && std::ranges::any_of(rows, [&latest](const auto& row) {
                                      return row.message_id == latest->message_id;
                                  });
    const auto oldest = std::chrono::time_point_cast<core::Timestamp::duration>(now) -
                        std::chrono::hours{presence_.deferred_max_age_hours};

    std::vector<core::DeferredTurn> expired;
    std::vector<core::DeferredTurn> superseded;
    std::vector<core::DeferredTurn> resumable;
    for (auto& row : rows) {
        if (row.received_at < oldest) {
            expired.push_back(row);
        } else if (latest && !latest_is_queued && said_after(*latest, row)) {
            /* A message of the chat the batch does not carry, said after this one: her reply to a later message, or
               the later message itself, answered while she was awake. Either way the queued answer would answer
               again. */
            superseded.push_back(row);
        } else {
            resumable.push_back(row);
        }
    }

    /* Removed before the turn is published: a crash or a stop between the two loses that turn rather than sending it
       twice, and a failed delete leaves every row where it was for the next tick. */
    auto removed = co_await deferred_->remove(tick_trace, rows);
    if (!removed) {
        tel::Warn("deferred: queue not cleared trace_id={} chat_id={} code={} — the queue waits for the next tick",
                  tick_trace, chat_id, removed.error().code_name());
        telemetry_->turn_deferred(core::DeferredStatus::failed);
        co_return;
    }
    for (const auto& row : expired) {
        tel::Debug("deferred: expired trace_id={} chat_id={} message_id={} due_at={}", row.trace_id, chat_id,
                   row.message_id, unix_seconds(row.due_at));
        telemetry_->turn_deferred(core::DeferredStatus::expired);
    }
    for (const auto& row : superseded) {
        tel::Debug("deferred: superseded trace_id={} chat_id={} message_id={} due_at={}", row.trace_id, chat_id,
                   row.message_id, unix_seconds(row.due_at));
        telemetry_->turn_deferred(core::DeferredStatus::superseded);
    }
    if (resumable.empty()) co_return;

    /* One turn for the chat, with a fresh trace of its own and every stored message as its burst: the turn handler
       treats them as the message that arrived, so the normal pause, prompt, style and send stages apply. The log names
       the trace, the chat and the due time — never what was said. */
    auto request = request_for(trace_id_(), resumable);
    const auto trace = request.trace_id;
    const auto due_at = unix_seconds(resumable.back().due_at);
    const auto count = resumable.size();
    bus_->publish(std::move(request));
    for (std::size_t index = 0; index < count; ++index)
        telemetry_->turn_deferred(core::DeferredStatus::resumed);
    tel::Info("deferred: resumed trace_id={} chat_id={} messages={} due_at={}", trace, chat_id, count, due_at);
}

aw::tpl::threading::tasks::Task<void> DeferredTurnScheduler::report_pending(core::TraceId trace) {
    auto pending = co_await deferred_->pending(trace);
    if (!pending) {
        tel::Warn("deferred: pending read failed trace_id={} code={}", trace, pending.error().code_name());
        telemetry_->turn_deferred(core::DeferredStatus::failed);
        co_return;
    }
    telemetry_->set_deferred_pending(*pending);
}

std::unique_ptr<IDeferredTurnScheduler> create_deferred_turn_scheduler(
    std::shared_ptr<aw::tobus::IEventBus> bus, std::shared_ptr<core::IDeferredTurnStore> deferred,
    std::shared_ptr<core::IMemoryStore> memory, std::shared_ptr<core::ITelemetry> telemetry,
    core::PresenceConfig presence, wall_clock_fn now, std::function<core::TraceId()> trace_id, sleep_fn sleep) {
    return std::make_unique<DeferredTurnScheduler>(std::move(bus), std::move(deferred), std::move(memory),
                                                   std::move(telemetry), presence, std::move(now), std::move(trace_id),
                                                   std::move(sleep));
}

} // namespace aw::smlq_sfw::brain
