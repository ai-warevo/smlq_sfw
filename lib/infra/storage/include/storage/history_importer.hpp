/** @file history_importer.hpp IHistoryImporter, ImportSummary and HistoryEmbedHook — a Telegram JSON export into the
    one store, in batches, resumably */

#ifndef STORAGE_HISTORY_IMPORTER_HPP
#define STORAGE_HISTORY_IMPORTER_HPP

/* A Telegram export is history the bot did not witness: the operator imports it once, before the channel starts, and
   the memory it lands in is the same conversation store everything else reads. The contract lives here rather than in
   `core` because the app is its only caller — only the store Brain reads belongs in `core`. */

#include "core/error.hpp"
#include "core/storage/memory_store.hpp"
#include "core/telemetry/itelemetry.hpp"
#include "core/types.hpp"

#include <aw/tpl/threading/tasks/task.hpp>

#include <cstddef>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

namespace aw::smlq_sfw::infra::storage {

/* What one run did, for the operator's summary line: the export it read, the content hash that identifies it, and the
   counts of everything it touched. `imported` is one record per row the store now holds (a re-export colliding on
   (chat, message) is that same row), `skipped` is a record that carried nothing to store, `quarantined` is one that
   could not be read. A rerun of a file whose content the store already holds writes nothing and answers
   `already_applied` with the counts at zero. */
struct ImportSummary {
    std::string source;
    std::string file_hash;
    std::size_t imported = 0;
    std::size_t skipped = 0;
    std::size_t quarantined = 0;
    std::size_t batches = 0;
    bool already_applied = false;
};

/* The caller's embedding step for one imported message, called after the batch that stored it committed. It is the
   caller's because only it holds the model client: this module stores text, and an embedding is enrichment. A hook
   that fails is one Warn here and nothing more — the message stays imported. */
/* ponytail: one serial embedding call per message — a batched request if a long import binds on latency. */
using HistoryEmbedHook = std::function<aw::tpl::threading::tasks::Task<std::expected<void, core::Error>>(
    core::TraceId trace_id, core::MemoryMessage message)>;

/* One import of one export file. It runs on the caller's task, as a command before the channel starts, and it is not
   a background job: the operator names the file and reads the summary. Every message is written through
   `IMemoryStore::save`, 500 to a transaction, and the `import_cursor` advances inside that same transaction, so an
   interrupted run resumes at its last committed batch instead of repeating it. A malformed record never stops the
   run. */
class IHistoryImporter {
public:
    IHistoryImporter() = default;
    virtual ~IHistoryImporter() = default;
    IHistoryImporter(const IHistoryImporter&) = delete;
    IHistoryImporter& operator=(const IHistoryImporter&) = delete;

    [[nodiscard]] virtual aw::tpl::threading::tasks::Task<std::expected<ImportSummary, core::Error>>
    import(core::TraceId trace_id, std::string export_path, HistoryEmbedHook embed) = 0;
};

/* Opens (creating and migrating) the database file and returns the importer over its own connection, so a batch's
   transaction covers exactly this run's rows and cursor. A failure is the connection's own — `storage_unavailable` or
   `memory_schema_error` — logged here. */
[[nodiscard]] std::expected<std::shared_ptr<IHistoryImporter>, core::Error>
create_history_importer(std::string_view db_path, std::shared_ptr<core::ITelemetry> telemetry);

} // namespace aw::smlq_sfw::infra::storage

#endif // STORAGE_HISTORY_IMPORTER_HPP
