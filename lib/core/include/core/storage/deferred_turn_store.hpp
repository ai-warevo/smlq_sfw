/** @file deferred_turn_store.hpp DeferredTurn, DeferredStatus-free IDeferredTurnStore — the durable queue of the
    messages that arrived while she slept */

#ifndef CORE_STORAGE_DEFERRED_TURN_STORE_HPP
#define CORE_STORAGE_DEFERRED_TURN_STORE_HPP

/* The sleep gate's queue as a query on an injected interface: Brain writes one row per message that arrived inside the
   shared night and reads the rows whose due time has arrived, and it never sees SQL, a connection or a schema. The
   queue lives in the one SQLite database (docs/MEMORY.md § Schema), so the row is a promise that survives a restart: a
   message the gate accepted is answered after the process that accepted it is gone.

   A row is one message, keyed by `(chat_id, message_id)` like the conversation it belongs to, and it is deleted when
   its turn is published (docs/EVENT_FLOW.md § The deferred turn). */

#include "core/error.hpp"
#include "core/types.hpp"

#include <aw/tpl/threading/tasks/task.hpp>

#include <cstddef>
#include <expected>
#include <string>
#include <vector>

namespace aw::smlq_sfw::core {

/* One message waiting for the end of the quiet window. `trace_id` is the trace of the turn that scheduled it — a
   resumption stamps a fresh one of its own — and `received_at` is the message's own date, exactly as the conversation
   store keeps it. `due_at` is the first instant after the window that swallowed it; `created_at` is when the gate wrote
   the row, the caller's clock rather than the store's, because it is what a reader compares against the row's age. */
struct DeferredTurn {
    ChatId chat_id{};
    MessageId message_id{};
    UserId sender_user_id{};
    TraceId trace_id;
    std::string text;
    Timestamp received_at;
    Timestamp due_at;
    Timestamp created_at;
};

/* The durable deferred queue, independent of the database behind it. Every method can fail — the store is I/O — and
   returns `std::expected` with `deferred_turn_store_failed`, logged before it is returned; the caller answers now or
   retries on its next tick, never losing a reply to the queue. */
class IDeferredTurnStore {
public:
    virtual ~IDeferredTurnStore() = default;

    /* Stores one message, idempotent by `(chat_id, message_id)`: a redelivery after a restart succeeds and keeps the
       row it already has, due time included, so the answer is scheduled once. */
    [[nodiscard]] virtual aw::tpl::threading::tasks::Task<std::expected<void, Error>> save(TraceId trace_id,
                                                                                           DeferredTurn turn) = 0;

    /* Every row whose due time is at or before `now`, oldest first, grouped by chat: what a tick may resume. */
    [[nodiscard]] virtual aw::tpl::threading::tasks::Task<std::expected<std::vector<DeferredTurn>, Error>>
    due(TraceId trace_id, Timestamp now) = 0;

    /* Deletes the rows given, in one transaction, and answers how many rows went — all of them or none. The tick
       removes a batch before it publishes the turn, so a row is never resumed twice. */
    [[nodiscard]] virtual aw::tpl::threading::tasks::Task<std::expected<std::size_t, Error>>
    remove(TraceId trace_id, std::vector<DeferredTurn> rows) = 0;

    /* How many messages wait: the gauge a tick reports after it read. */
    [[nodiscard]] virtual aw::tpl::threading::tasks::Task<std::expected<std::size_t, Error>>
    pending(TraceId trace_id) = 0;
};

} // namespace aw::smlq_sfw::core

#endif // CORE_STORAGE_DEFERRED_TURN_STORE_HPP
