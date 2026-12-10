# 128 — storage: a note is stored and found by keyword or meaning

**Status: decided, not implemented.**

## Why

A code, a server flag or a flight number stated once in chat is buried by the conversation around it, and message
recall ranks by meaning alone — an exact code is the one thing embeddings are worst at. [MVP Tools](mvp_tools.md)
gains the two tools that use it in task 129; this task is the durable, chat-scoped store they read and write.

## Acceptance Criteria

1. The next free migration creates `notes(id INTEGER PRIMARY KEY, chat_id INTEGER NOT NULL, text TEXT NOT NULL,
   created_at TEXT NOT NULL)` with `(chat_id, created_at DESC)` indexed, and
   `note_embeddings(note_id INTEGER PRIMARY KEY REFERENCES notes(id) ON DELETE CASCADE, model TEXT NOT NULL,
   dimension INTEGER NOT NULL CHECK(dimension > 0), vector BLOB NOT NULL, created_at TEXT NOT NULL)`; the `down`
   drops both.
2. `IMemoryStore` gains `save_note(TraceId, ChatId, std::string) -> std::int64_t` (the new row id),
   `save_note_embedding(TraceId, std::int64_t, std::string model, std::vector<float>)`,
   `notes_matching(TraceId, ChatId, std::string needle, std::size_t limit)` and
   `similar_notes(TraceId, ChatId, std::string model, std::vector<float>, std::size_t limit)`; every implementation
   and test fake is updated.
3. Bounds: text 1–2,000 characters; at most `kMaxNotesPerChat = 500` notes per chat, and a save past it is
   `note_limit_reached` (406, added to `core/error.hpp`/`error.cpp` in the storage range); the keyword search is
   `LIKE` over the chat's notes with `%`, `_` and `\` escaped and an `ESCAPE '\'` clause, newest first (ASCII
   case-insensitive only — a `ponytail:` marker names the ceiling and FTS5 as the upgrade); the similarity search
   ranks the chat's newest `kNoteSearchCandidates = 500` embedded notes, skipping a model or dimension mismatch and
   a BLOB of the wrong length.
4. Notes are their own table: message retention never deletes them, and deleting a note cascades its vector. A note
   is chat-scoped like a message: another chat's notes are never read.
5. No note text reaches a log or a metric label; the store's failures are its usual `Error` line and counter.
6. `lib/infra/storage/tests/storage_test.cpp` (or a new `notes_store_test.cpp`) pins: the migration and its `down`;
   save and read; keyword matching, escaping and exact Russian case; the cosine ranking and the skips; chat scope;
   the 500-note cap; the vector cascade.
7. `docs/MEMORY.md` § The database/§ Schema gains a short § Notes (durable, chat-scoped, not message memory, never
   logged).
8. `make test PRESET=gcc-15-debug` passes.
9. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
10. One commit: `feat(storage): a note is stored and found by keyword or meaning`, deleting this task file.

## Files

1. The migration and `lib/infra/storage/src/migrator.cpp`.
2. `lib/core/include/core/storage/memory_store.hpp`.
3. `lib/infra/storage/src/sqlite_memory_store.{hpp,cpp}`; the note half may live in a new
   `sqlite_note_store.cpp` to respect the 500-line limit.
4. `lib/core/include/core/error.hpp`, `lib/core/src/error.cpp`.
5. The storage tests and every `IMemoryStore` fake.
6. `docs/MEMORY.md`.

## Dependencies

- After 093. Runs immediately before 129, the phase's task that calls it.

## Out of scope

- FTS5: it is not compiled into the pinned SQLite, and 500 notes per chat do not need an index; the `LIKE` scan is
  the ceiling named in the code.
- Note deletion or editing, a per-note expiry and a cross-chat search.
- Redaction: a note is deliberately the user's reference data (a code, a flag) and is never logged.
