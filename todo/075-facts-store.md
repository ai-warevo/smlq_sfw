# 075 — memory: a fact is one row per chat and key

**Status: decided, not implemented.**

## Why

The first phase of [MVP Facts](mvp_facts.md) is the store the later two commits read and write: a fact is a
`(chat_id, key)` row with a value, a confidence and its provenance, so it is explainable and diffable instead of free
text. The database is the one SQLite file that already holds the conversation, and `core::IMemoryStore` is the seam
Brain reads through, so the table arrives behind that interface and never reaches a domain.

## Acceptance Criteria

1. The next free migration file under `lib/infra/storage/src/migrations/` creates the `facts` table exactly as
   [MVP Facts](mvp_facts.md) § Schema states (`id`, `chat_id`, `key`, `value`, `confidence` with its `CHECK`,
   `source_message_id`, `updated_at`, `UNIQUE(chat_id, key)`), and its `down` drops the table, the way 001 and 002
   do.
2. `core::UserFact` is declared in `lib/core/include/core/storage/memory_store.hpp`, and `IMemoryStore` gains
   `upsert_fact(TraceId, UserFact)` and `facts_for(TraceId, ChatId, double min_confidence, std::size_t limit)`, both
   returning `std::expected<…, Error>` with a stable code.
3. `upsert_fact` updates the row on `(chat_id, key)`, never appends a duplicate, and a write whose confidence is lower
   than the stored one keeps the stored value and confidence ([MVP Facts](mvp_facts.md) § Technical Decisions 4).
4. `facts_for` returns newest-updated first, filtered by `confidence >= min_confidence`, at most `limit` rows; an
   out-of-range confidence is refused with `FACT_CONFIDENCE_INVALID` before any statement runs, never clamped.
5. `ErrorCode::FACT_CONFIDENCE_INVALID` exists in `lib/core/include/core/error.hpp` and in
   `code_name()` in `lib/core/src/error.cpp`; the store logs before it returns.
6. Every `IMemoryStore` implementation and test fake compiles and passes: `SqliteMemoryStore` and the four fakes in
   `lib/domains/brain/tests/brain_test.cpp`, `lib/domains/brain/tests/test_llm.cpp`,
   `app/tests/test_memory_writer.cpp`, `app/tests/test_retention.cpp`.
7. `lib/infra/storage/tests/storage_test.cpp` pins upsert and uniqueness, the confidence bounds, the lower-confidence
   no-overwrite and the `facts_for` floor and order on a fixture database.
8. `docs/MEMORY.md` lists `facts` in § The database, § Schema and the migration list.
9. `make test PRESET=gcc-15-debug` passes (the diff touches `CMakeLists.txt` and headers).
10. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
11. One commit: `feat(memory): a fact is one row per chat and key`, deleting this task file.

## Files

1. `lib/infra/storage/src/migrations/` — the new `…_facts.hpp` pair.
2. `lib/infra/storage/src/migrator.cpp` — the new step in version order.
3. `lib/core/include/core/storage/memory_store.hpp` — `UserFact`, the two methods.
4. `lib/infra/storage/src/sqlite_memory_store.{hpp,cpp}`, `lib/core/src/error.cpp`, `lib/core/include/core/error.hpp`.
5. The four test fakes listed in criterion 6; `lib/infra/storage/tests/storage_test.cpp`.
6. `docs/MEMORY.md`.

## Dependencies

- None.

## Out of scope

- Extraction and the confidence floor in the prompt — tasks 076 and 077.
- Any change to `facts_for` caching or pagination: the section reads at most 20 rows.
