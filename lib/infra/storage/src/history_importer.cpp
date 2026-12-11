/** @file history_importer.cpp SqliteHistoryImporter: the export's hash and cursor, batches of 500 rows committed with
    the cursor that covers them, the quarantine of what could not be read, and the embedding hook after each commit */

#include "storage/history_importer.hpp"

#include "database.hpp"
#include "history_export_parser.hpp"
#include "sha256/sha256.hpp"
#include "sqlite_memory_store.hpp"
#include "sqlite_statement.hpp"

#include "telemetry/logger.hpp"

#include <fmt/core.h>

#include <cstddef>
#include <expected>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::infra::storage {

namespace {

/* One transaction's worth of rows: a local file's 500 inserts are a few milliseconds, and one batch keeps the WAL
   from growing with the whole export. Pinned by docs/MEMORY.md. */
constexpr std::size_t kBatchSize = 500;

/* The cursor row of the content this file holds, whichever path it was first imported from: a re-export under another
   name is the same content, so the hash — not the path — is what an import is recognised by. Newest row first,
   because more than one path can name one content. */
constexpr const char* kSelectCursor =
    "SELECT last_record_key FROM import_cursor WHERE file_hash = ? ORDER BY rowid DESC LIMIT 1";
/* `source` is the row's identity; the update path is the same import resumed under a name it already had, and it
   replaces the hash too, so a re-export that changed the file restarts from the first record. */
constexpr const char* kUpsertCursor =
    "INSERT INTO import_cursor (source, file_hash, last_record_key, updated_at) VALUES (?, ?, ?, "
    "strftime('%Y-%m-%dT%H:%M:%SZ','now')) ON CONFLICT(source) DO UPDATE SET file_hash = excluded.file_hash, "
    "last_record_key = excluded.last_record_key, updated_at = excluded.updated_at";

/* The one shape a failure takes here: logged at Error with its code, then returned. */
core::Error failure(core::ErrorCode code, std::string message, const core::TraceId& trace_id) {
    const core::Error error{code, std::move(message), trace_id};
    tel::Error("storage: {} trace_id={} code={} ({})", error.message, trace_id, static_cast<int>(error.code),
               error.code_name());
    return error;
}

/* A transaction statement, run through SQLite's own exec. A failure is `storage_query_fail`: a lock past the busy
   timeout, a disk that refused the write, a corrupted file. */
std::expected<void, core::Error> exec(sqlite3* db, std::string_view sql, std::string_view what,
                                      const core::TraceId& trace_id) {
    char* message = nullptr;
    const int rc = sqlite3_exec(db, std::string{sql}.c_str(), nullptr, nullptr, &message);
    if (rc == SQLITE_OK) return {};
    const std::string text = message != nullptr ? std::string{message} : std::string{sqlite3_errmsg(db)};
    sqlite3_free(message);
    return std::unexpected(failure(core::ErrorCode::storage_query_fail,
                                   fmt::format("{} failed: {} (sqlite {})", what, text, rc), trace_id));
}

/* ponytail: the export is held and parsed whole in RAM — a streaming reader if a multi-gigabyte export binds. */
std::expected<std::string, core::Error> read_file(const std::string& path, const core::TraceId& trace_id) {
    std::ifstream file{path, std::ios::binary};
    if (!file)
        return std::unexpected(failure(core::ErrorCode::memory_import_invalid,
                                       fmt::format("cannot read the export '{}'", path), trace_id));
    return std::string{std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{}};
}

/* One connection of its own, and the store over it: a batch's transaction then covers this run's rows and its cursor
   and nothing else the process is doing. The store closes the connection, so it is declared last and `db_` is only
   borrowed for the cursor statements and the transaction. */
class SqliteHistoryImporter final : public IHistoryImporter {
public:
    SqliteHistoryImporter(sqlite3* db, std::shared_ptr<core::ITelemetry> telemetry)
        : db_(db),
          telemetry_(std::move(telemetry)),
          store_(db_, telemetry_) {}

    [[nodiscard]] aw::tpl::threading::tasks::Task<std::expected<ImportSummary, core::Error>>
    import(core::TraceId trace_id, std::string export_path, HistoryEmbedHook embed) override;

private:
    /* The committed cursor of the content `file_hash` names: none when the store has never seen it, an empty key when
       an import of it started and stored nothing. */
    std::expected<std::optional<std::string>, core::Error> stored_cursor(const std::string& file_hash,
                                                                         const core::TraceId& trace_id);
    std::expected<void, core::Error> write_cursor(const std::string& cursor_key, const std::string& file_hash,
                                                  const std::string& source, const core::TraceId& trace_id);
    /* One transaction: the messages, then the cursor that covers them. A failed statement rolls the batch back whole,
       so the cursor never claims a row that is not there. */
    aw::tpl::threading::tasks::Task<std::expected<void, core::Error>>
    commit_batch(core::TraceId trace_id, std::string file_hash, std::string source,
                 std::vector<core::MemoryMessage> messages, std::string last_key);
    /* After a commit, once per stored message: the caller's embedding, whose failure costs the recall of that message
       and nothing else. Static: it touches no connection and no member. */
    static aw::tpl::threading::tasks::Task<void> embed_batch(HistoryEmbedHook hook, core::TraceId trace_id,
                                                             std::string source,
                                                             std::vector<core::MemoryMessage> messages);

    sqlite3* db_;
    std::shared_ptr<core::ITelemetry> telemetry_;
    SqliteMemoryStore store_;
};

std::expected<std::optional<std::string>, core::Error>
SqliteHistoryImporter::stored_cursor(const std::string& file_hash, const core::TraceId& trace_id) {
    Statement stmt(db_, kSelectCursor);
    if (stmt.rc() != SQLITE_OK)
        return std::unexpected(
            failure(core::ErrorCode::storage_query_fail,
                    fmt::format("history import cursor read failed: {} (sqlite {})", sqlite3_errmsg(db_), stmt.rc()),
                    trace_id));
    if (const int rc = bind_text(stmt.get(), 1, file_hash); rc != SQLITE_OK)
        return std::unexpected(failure(core::ErrorCode::storage_query_fail,
                                       fmt::format("history import cursor bind failed: {}", sqlite3_errmsg(db_), rc),
                                       trace_id));
    const int rc = sqlite3_step(stmt.get());
    if (rc == SQLITE_DONE) return std::optional<std::string>{};
    if (rc != SQLITE_ROW)
        return std::unexpected(failure(
            core::ErrorCode::storage_query_fail,
            fmt::format("history import cursor read failed: {} (sqlite {})", sqlite3_errmsg(db_), rc), trace_id));
    if (sqlite3_column_type(stmt.get(), 0) == SQLITE_NULL) return std::optional<std::string>{std::string{}};
    return std::optional<std::string>{column_text(stmt.get(), 0)};
}

std::expected<void, core::Error> SqliteHistoryImporter::write_cursor(const std::string& cursor_key,
                                                                     const std::string& file_hash,
                                                                     const std::string& source,
                                                                     const core::TraceId& trace_id) {
    Statement stmt(db_, kUpsertCursor);
    if (stmt.rc() != SQLITE_OK)
        return std::unexpected(
            failure(core::ErrorCode::storage_query_fail,
                    fmt::format("history import cursor write failed: {} (sqlite {})", sqlite3_errmsg(db_), stmt.rc()),
                    trace_id));
    int rc = bind_text(stmt.get(), 1, source);
    if (rc == SQLITE_OK) rc = bind_text(stmt.get(), 2, file_hash);
    if (rc == SQLITE_OK) rc = bind_text(stmt.get(), 3, cursor_key);
    if (rc != SQLITE_OK) {
        return std::unexpected(failure(core::ErrorCode::storage_query_fail,
                                       fmt::format("history import cursor bind failed: {}", sqlite3_errmsg(db_)),
                                       trace_id));
    }
    if (const int step = sqlite3_step(stmt.get()); step != SQLITE_DONE) {
        return std::unexpected(failure(
            core::ErrorCode::storage_query_fail,
            fmt::format("history import cursor write failed: {} (sqlite {})", sqlite3_errmsg(db_), step), trace_id));
    }
    return {};
}

aw::tpl::threading::tasks::Task<std::expected<void, core::Error>>
SqliteHistoryImporter::commit_batch(core::TraceId trace_id, std::string file_hash, std::string source,
                                    std::vector<core::MemoryMessage> messages, std::string last_key) {
    if (auto begun = exec(db_, "BEGIN IMMEDIATE", "history import begin", trace_id); !begun)
        co_return std::unexpected(std::move(begun.error()));
    for (const auto& message : messages) {
        auto saved = co_await store_.save(trace_id, message);
        if (!saved) {
            std::ignore = exec(db_, "ROLLBACK", "history import rollback", trace_id);
            co_return std::unexpected(std::move(saved.error()));
        }
    }
    if (auto written = write_cursor(last_key, file_hash, source, trace_id); !written) {
        std::ignore = exec(db_, "ROLLBACK", "history import rollback", trace_id);
        co_return std::unexpected(std::move(written.error()));
    }
    if (auto committed = exec(db_, "COMMIT", "history import commit", trace_id); !committed)
        co_return std::unexpected(std::move(committed.error()));
    co_return std::expected<void, core::Error>{};
}

aw::tpl::threading::tasks::Task<void> SqliteHistoryImporter::embed_batch(HistoryEmbedHook hook, core::TraceId trace_id,
                                                                         std::string source,
                                                                         std::vector<core::MemoryMessage> messages) {
    for (const auto& message : messages) {
        auto embedded = co_await hook(trace_id, message);
        if (!embedded) {
            tel::Warn("storage: history import embedding skipped trace={} source={} chat={} msg={} code={} — the "
                      "message stays imported",
                      trace_id, source, message.chat_id, message.message_id, embedded.error().code_name());
        }
    }
    co_return;
}

aw::tpl::threading::tasks::Task<std::expected<ImportSummary, core::Error>>
SqliteHistoryImporter::import(core::TraceId trace_id, std::string export_path, HistoryEmbedHook embed) {
    auto bytes = read_file(export_path, trace_id);
    if (!bytes) co_return std::unexpected(std::move(bytes.error()));
    const std::string hash = shared::sha256_hex(*bytes);
    auto parsed = parse_export(*bytes, trace_id);
    if (!parsed) co_return std::unexpected(std::move(parsed.error()));

    ImportSummary summary;
    summary.source = export_path;
    summary.file_hash = hash;

    /* Already applied: this content's cursor is the file's own last entry, so every record is in the store and a
       rerun writes nothing. An empty key is the other cursor state — a run that stored nothing — and starts over. */
    std::optional<std::string> resume;
    auto stored = stored_cursor(summary.file_hash, trace_id);
    if (!stored) co_return std::unexpected(std::move(stored.error()));
    if (stored->has_value()) {
        const auto& last = stored->value();
        if (!last.empty() && (parsed->entries.empty() || last == parsed->entries.back().key)) {
            summary.already_applied = true;
            tel::Info("storage: history import already applied trace={} source={} hash={}", trace_id, export_path,
                      summary.file_hash);
            co_return summary;
        }
        if (!last.empty()) resume = last;
    }
    tel::Info("storage: history import start trace={} source={} hash={} entries={}", trace_id, export_path,
              summary.file_hash, parsed->entries.size());

    const auto count_batch = [&](std::size_t records, const std::string& cursor_key) {
        summary.imported += records;
        ++summary.batches;
        for (std::size_t index = 0; index < records; ++index)
            telemetry_->history_import_record(core::HistoryImportStatus::imported);
        telemetry_->history_import_batch();
        tel::Debug("storage: history import batch trace={} source={} records={} batch={} cursor={}", trace_id,
                   export_path, records, summary.batches, cursor_key);
    };

    const std::string resume_key = resume.value_or(std::string{});
    std::vector<core::MemoryMessage> pending;
    std::string committed = resume_key;
    std::string last_consumed;
    bool resumed = resume_key.empty(); /* an empty key is no resume: the setting only ever holds a real one */
    for (const auto& entry : parsed->entries) {
        if (!resumed) {
            /* The entries before the cursor are the batches an earlier run committed: passed, never counted again. */
            if (entry.key == resume_key) resumed = true;
            continue;
        }
        last_consumed = entry.key;
        if (entry.kind == ExportEntryKind::message) {
            pending.push_back(entry.message);
        } else if (entry.kind == ExportEntryKind::quarantined) {
            ++summary.quarantined;
            telemetry_->history_import_record(core::HistoryImportStatus::quarantined);
            tel::Warn("storage: history import quarantined trace={} source={} record={} reason={}", trace_id,
                      export_path, entry.key, entry.reason);
        } else {
            ++summary.skipped;
            telemetry_->history_import_record(core::HistoryImportStatus::skipped);
        }
        if (pending.size() < kBatchSize) continue;
        if (auto flushed = co_await commit_batch(trace_id, summary.file_hash, export_path, pending, last_consumed);
            !flushed) {
            co_return std::unexpected(std::move(flushed.error()));
        }
        count_batch(pending.size(), last_consumed);
        committed = last_consumed;
        if (embed) co_await embed_batch(embed, trace_id, export_path, pending);
        pending.clear();
    }
    /* The tail: the last rows, or only the entries after the last full batch, which the cursor still has to cover. */
    if (!pending.empty() || (!last_consumed.empty() && last_consumed != committed)) {
        if (auto flushed = co_await commit_batch(trace_id, summary.file_hash, export_path, pending, last_consumed);
            !flushed) {
            co_return std::unexpected(std::move(flushed.error()));
        }
        count_batch(pending.size(), last_consumed);
        if (embed) co_await embed_batch(embed, trace_id, export_path, pending);
    }

    tel::Info("storage: history import done trace={} source={} hash={} imported={} skipped={} quarantined={} "
              "batches={}",
              trace_id, export_path, summary.file_hash, summary.imported, summary.skipped, summary.quarantined,
              summary.batches);
    co_return summary;
}

} // namespace

std::expected<std::shared_ptr<IHistoryImporter>, core::Error>
create_history_importer(std::string_view db_path, std::shared_ptr<core::ITelemetry> telemetry) {
    auto db = open_database(db_path, *telemetry);
    if (!db) return std::unexpected(std::move(db.error()));
    return std::shared_ptr<IHistoryImporter>(new SqliteHistoryImporter(*db, std::move(telemetry)));
}

} // namespace aw::smlq_sfw::infra::storage
