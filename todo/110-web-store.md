# 110 — app,storage: configured feeds poll into the store

**Status: decided, not implemented.**

## Why

A fetched document must outlive the request and reach Brain through the one database, exactly like the conversation.
[MVP Web](mvp_web.md) § Ingestion stores metadata and excerpts — never raw pages — and a 60-minute per-source window
keeps a 15-minute poll from duplicating what it already has.

## Acceptance Criteria

1. The next free migration file creates `web_documents` (canonical URL hash, source URL, title, excerpt, fetched at,
   with the dedup lookup indexed) and its `down` drops it.
2. `IMemoryStore` gains `save_web_document` and `recent_web_documents(limit)`; the store is the one database seam, so
   the write goes there rather than through a second interface or a second file, and every implementation and test
   fake is updated (`SqliteMemoryStore`, the four fakes in `lib/domains/brain/tests/brain_test.cpp` and
   `lib/domains/brain/tests/test_llm.cpp`, `app/tests/test_memory_writer.cpp`, `app/tests/test_retention.cpp`).
3. `app/src/wiring/web_ingest.{hpp,cpp}` owns the poll loop: every 15 minutes on the injected clock it fetches each
   configured feed, stores an accepted document, and publishes `WebContentEvent`; the loop is cancelled and joined in
   the shutdown order, like retention.
4. Deduplication is the canonical URL hash plus `web.dedup_minutes` (60): a repeat inside the window stores nothing
   and publishes nothing; outside it, a changed excerpt is a new document.
5. `web_items_total{status}` and `web_bytes` are served on `/metrics`; a store failure is one `Error` and the poll
   continues on the next interval, never a tight retry.
6. `app/tests/` pins the poll cadence on an injected clock, the dedup window (inside/outside), the store failure path
   and the event publication with a fake source and a fake store.
7. `docs/MEMORY.md` lists `web_documents` in § The database and § Schema, and `docs/MEMORY.md`/`docs/DEPENDENCIES.md`
   note that a document is metadata and an excerpt, never a raw page.
8. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
9. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
10. One commit: `feat(app,storage): configured feeds poll into the store`, deleting this task file.

## Files

1. `lib/infra/storage/src/migrations/` — the `web_documents` pair; `lib/infra/storage/src/migrator.cpp`.
2. `lib/core/include/core/storage/memory_store.hpp`, `lib/infra/storage/src/sqlite_memory_store.{hpp,cpp}` and the
   four test fakes.
3. `app/src/wiring/web_ingest.{hpp,cpp}`, `app/src/wiring/graph.{hpp,cpp}`, `app/src/runtime.cpp`.
4. `lib/core/include/core/telemetry/itelemetry.hpp`, `lib/infra/telemetry/src/metrics.cpp`.
5. `app/tests/`, `docs/MEMORY.md`.

## Dependencies

- After 109.

## Out of scope

- The prompt section — task 111.
- Fetching a URL because a conversation mentioned it: the phase's sources are configured feeds and explicit URLs.
