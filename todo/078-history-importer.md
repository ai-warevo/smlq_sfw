# 078 — storage: a Telegram JSON export imports into memory

**Status: decided, not implemented.**

## Why

A fresh installation starts with an empty memory, although Telegram already holds years of the conversation.
[MVP History import](mvp_history_import.md) reads a Telegram JSON export into the one store, batched and resumable,
and this commit is the importer itself: the contract, the parser, the cursor and the quarantine. The app is its only
caller, so the contract lives in `lib/infra/storage`'s public include and never widens `core`.

## Acceptance Criteria

1. `IHistoryImporter` and `ImportSummary` are declared in
   `lib/infra/storage/include/storage/history_importer.hpp` and implemented in that module; the interface takes the
   export path and an injected per-message embedding hook (a coroutine-returning callable), so the module never links
   the model client.
2. The importer parses the export's chats and messages, normalizes every timestamp to UTC whole seconds in the
   store's fixed-width form, and writes `MemoryMessage` rows with `source = "imported"` through
   `IMemoryStore::save`.
3. Idempotency is the file hash plus `UNIQUE(chat_id, message_id)`: importing the same export twice adds nothing, and
   a re-export with the same content is recognised as already applied.
4. The next free migration file creates `import_cursor` exactly as [MVP History import](mvp_history_import.md) §
   Schema states, and the cursor advances only after its batch of 500 commits, so an interrupted import resumes
   instead of repeating; `down` drops the table.
5. A malformed record is counted, quarantined with its source key and its reason, and the import continues; it never
   aborts the run and never loses the well-formed records of its batch.
6. `history_import_records_total{status}` and `history_import_batches_total` are served on `/metrics` through
   `ITelemetry`; `ErrorCode::MEMORY_IMPORT_INVALID` exists in `core/error.hpp`/`error.cpp`; the log names the source
   file, its hash and the batch counts, never message text.
7. `lib/infra/storage/tests/storage_test.cpp` (or a new `history_import_test.cpp`) pins batch commit, cursor advance,
   idempotent rerun, resume from the cursor, the malformed quarantine and UTC normalization, on a temporary file.
8. The embedding hook is called after its message row commits, and a failed embedding is logged and ignored — the
   message stays imported ([MVP History import](mvp_history_import.md) § Importer).
9. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes (the importer runs on the caller's task
   and the hook is a coroutine).
10. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
11. One commit: `feat(storage): a Telegram JSON export imports into memory`, deleting this task file.

## Files

1. `lib/infra/storage/include/storage/history_importer.hpp`, `lib/infra/storage/src/history_importer.cpp`,
   `lib/infra/storage/src/history_export_parser.{hpp,cpp}`.
2. `lib/infra/storage/src/migrations/` — the `import_cursor` pair; `lib/infra/storage/src/migrator.cpp`.
3. `lib/infra/storage/CMakeLists.txt`; `lib/core/include/core/error.hpp`, `lib/core/src/error.cpp`.
4. `lib/core/include/core/telemetry/itelemetry.hpp`, `lib/infra/telemetry/src/metrics.cpp`.
5. The tests above; `docs/MEMORY.md` (schema and migration list) once the app path lands in 079.

## Dependencies

- After 075 is not required; it needs only the store and the migration machinery already in the tree.

## Out of scope

- The CLI flag, the summary the operator sees and the embedding hook's implementation — task 079.
- A background or scheduled import: this is an operator command.
- Importing anything but a Telegram JSON export (no HTML export, no TDLib dump).
