/** @file history_export_parser.hpp parse_export — a Telegram JSON export's chats and messages as the entries an import
    walks in file order */

#ifndef STORAGE_HISTORY_EXPORT_PARSER_HPP
#define STORAGE_HISTORY_EXPORT_PARSER_HPP

/* The export's schema is Telegram's own (core.telegram.org/import-export): `chats.list[]` of chats, each with
   `messages[]`, and a message's `date_unixtime` as its absolute instant. Only `chats.list` is read, plus a
   single-chat export's root object; `left_chats` is not imported. */

#include "core/error.hpp"
#include "core/storage/memory_store.hpp"

#include <cstdint>
#include <expected>
#include <string>
#include <string_view>
#include <vector>

namespace aw::smlq_sfw::infra::storage {

/* What became of one export entry. `message` is what the import stores, `skipped` carried nothing to store (a service
   message, or a media message with no text), `quarantined` could not be read at all. */
enum class ExportEntryKind : std::uint8_t { message, skipped, quarantined };

/* One entry of the export in file order. `key` is the entry's identity inside the file — `<chat_id>:<message_id>`, or
   `record:<n>` for an entry with no readable ids — which is the cursor's value and the quarantine line's label; it
   never carries message text. `reason` is a fixed sentence from this parser, never a field of the export, so a
   quarantined record's content cannot reach the log through it. */
struct ExportEntry {
    std::string key;
    ExportEntryKind kind = ExportEntryKind::message;
    core::MemoryMessage message;
    std::string reason;
};

struct ExportContents {
    std::vector<ExportEntry> entries;
};

/* Parses an export's JSON text: every chat's messages in file order, each date as its `date_unixtime` (the export's
   UTC instant — the local `date` field is never read), each direction from `personal_information.user_id` when the
   export names it. A document that is not an export at all is `memory_import_invalid`; a single unreadable record is
   one quarantined entry, never a failed parse. */
[[nodiscard]] std::expected<ExportContents, core::Error> parse_export(std::string_view text,
                                                                      const core::TraceId& trace_id);

} // namespace aw::smlq_sfw::infra::storage

#endif // STORAGE_HISTORY_EXPORT_PARSER_HPP
