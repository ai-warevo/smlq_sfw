# MVP History import

## Goal

The bot learns the conversations that happened before it ran, from a Telegram JSON export, so a fresh installation does not start with an empty memory.

## Scope

- Parse a Telegram JSON export into the memory store.
- Batch commits with a resumable cursor.
- Idempotent reruns and a quarantine for malformed records.

## Modules

### Importer

- `IHistoryImporter` declared in `lib/infra/storage/include/storage/history_importer.hpp` and implemented in that module: the app is its only caller, so it is the storage module's public contract rather than a `core` one (only the store Brain reads belongs in `core`).
- Parse the export's chats and messages, normalize every timestamp to UTC, and commit batches of 500.
- Idempotency: the file hash plus `(source_chat_id, source_message_id)` uniqueness — importing the same file twice adds nothing.
- `import_cursor` advances only after a batch commits, so an interrupted import resumes instead of repeating.
- Embedding work is queued after the message rows commit (when Recall is in the tree); a failed embedding is retried independently of the import.
- A malformed record is counted, quarantined with its source key, and the import continues.

## Observability

- Add `history_import_records_total{status}` and `history_import_batches_total`.
- Add `MEMORY_IMPORT_INVALID`.
- Log the source, the file hash and the batch counts — never message text.

## Technical Decisions

1. Import runs as a command, not as a background job: an operator chooses the file and sees the summary before the bot starts.
2. Batches of 500 keep one transaction bounded and the WAL small.
3. The cursor is keyed by source file hash, so a re-export with the same content is recognised as already applied.
4. Malformed records never abort an import; they are quarantined and counted.

## Target Modules & Interfaces

- **Storage**: `IHistoryImporter`, `ImportSummary` (the module's public include).
- **CLI**: `--import-history <path>` in `app/src/app.cpp`.
- **Tables**: `import_cursor`.
- **Metrics/tests**: batch commit, cursor advance, idempotent rerun, malformed quarantine, UTC normalization.

## Schema

Added to `state.sqlite3` ([Memory § Schema](../docs/MEMORY.md#schema)) by this phase's migration.

```sql
CREATE TABLE import_cursor (
  source TEXT PRIMARY KEY,
  file_hash TEXT NOT NULL,
  last_record_key TEXT,
  updated_at TEXT NOT NULL
);
```

## Success Criteria

- [ ] A Telegram JSON export lands in memory with its timestamps normalized to UTC.
- [ ] Importing the same export twice changes nothing.
- [ ] An interrupted import resumes from its cursor.
- [ ] Malformed records are quarantined, counted and do not abort the import.
