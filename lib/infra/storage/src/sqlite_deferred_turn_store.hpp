/** @file sqlite_deferred_turn_store.hpp SqliteDeferredTurnStore: IDeferredTurnStore over one SQLite connection,
    serialised by a mutex */

#ifndef STORAGE_SQLITE_DEFERRED_TURN_STORE_HPP
#define STORAGE_SQLITE_DEFERRED_TURN_STORE_HPP

#include "core/storage/deferred_turn_store.hpp"
#include "core/telemetry/itelemetry.hpp"

#include <sqlite3.h>

#include <cstddef>
#include <expected>
#include <memory>
#include <mutex>
#include <string_view>
#include <vector>

namespace aw::smlq_sfw::infra::storage {

/* One connection of the queue, one statement at a time — the same shape and the same mutex reason as
   `SqliteMemoryStore`: SQLite serialises writers itself, and the mutex keeps one writer transaction open at a time in
   this process. A call is synchronous inside a coroutine, bounded by the 5 s `busy_timeout` the opener sets. */
class SqliteDeferredTurnStore final : public core::IDeferredTurnStore {
public:
    /* Takes ownership of an opened, migrated connection. */
    SqliteDeferredTurnStore(sqlite3* db, std::shared_ptr<core::ITelemetry> telemetry);
    ~SqliteDeferredTurnStore() override;
    SqliteDeferredTurnStore(const SqliteDeferredTurnStore&) = delete;
    SqliteDeferredTurnStore& operator=(const SqliteDeferredTurnStore&) = delete;

    [[nodiscard]] aw::tpl::threading::tasks::Task<std::expected<void, core::Error>>
    save(core::TraceId trace_id, core::DeferredTurn turn) override;
    [[nodiscard]] aw::tpl::threading::tasks::Task<std::expected<std::vector<core::DeferredTurn>, core::Error>>
    due(core::TraceId trace_id, core::Timestamp now) override;
    [[nodiscard]] aw::tpl::threading::tasks::Task<std::expected<std::size_t, core::Error>>
    remove(core::TraceId trace_id, std::vector<core::DeferredTurn> rows) override;
    [[nodiscard]] aw::tpl::threading::tasks::Task<std::expected<std::size_t, core::Error>>
    pending(core::TraceId trace_id) override;

private:
    std::expected<void, core::Error> save_now(const core::TraceId& trace_id, const core::DeferredTurn& turn);
    std::expected<std::vector<core::DeferredTurn>, core::Error> due_now(const core::TraceId& trace_id,
                                                                        core::Timestamp now);
    std::expected<std::size_t, core::Error> remove_now(const core::TraceId& trace_id,
                                                       const std::vector<core::DeferredTurn>& rows);

    /* The one place a SQLite failure becomes a `core::Error`: it logs the line and counts
       `sqlite_errors_total`. The caller still reports the operation's own outcome. */
    [[nodiscard]] core::Error failure(int rc, std::string_view what, const core::TraceId& trace_id);

    /* A row this store did not write — a timestamp it cannot parse. */
    [[nodiscard]] core::Error malformed(std::string message, const core::TraceId& trace_id);

    /* Runs one `sqlite3_exec` statement and answers SQLite's own message on failure. */
    [[nodiscard]] std::expected<void, core::Error> exec(std::string_view sql, std::string_view what,
                                                        const core::TraceId& trace_id);

    sqlite3* db_;
    std::shared_ptr<core::ITelemetry> telemetry_;
    std::mutex mutex_;
};

} // namespace aw::smlq_sfw::infra::storage

#endif // STORAGE_SQLITE_DEFERRED_TURN_STORE_HPP
