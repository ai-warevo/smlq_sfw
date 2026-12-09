# 086 — brain: a bounded mood is persisted per chat

**Status: decided, not implemented.**

## Why

A companion whose tone never moves is a search box. [MVP Mood](mvp_mood.md) gives the bot a small continuous state
— valence, arousal, energy — that persists in the one database and is read back on first use. This commit is the
engine, the table and the deterministic update; the model's suggestion arrives in 087 and the prompt section in 088.

## Acceptance Criteria

1. The next free migration file creates `mood_state` exactly as [MVP Mood](mvp_mood.md) § Schema states (`chat_id`
   primary key, the three reals, `updated_at`), and its `down` drops it.
2. `brain::IMoodEngine`, `MoodState` (valence −1..1, arousal 0..1, energy 0..1) and `MoodSignal` are declared in
   `lib/domains/brain/include/brain/` and implemented in `brain/src/character/`; `MoodState` derives its label —
   `sad`, `neutral`, `happy` — from the state, and the label is an enum, not free text.
3. The engine persists through `IMemoryStore` (a read and a write on the conversation store, no second database), so
   every `IMemoryStore` implementation and test fake is updated: `SqliteMemoryStore` and the four fakes in
   `lib/domains/brain/tests/brain_test.cpp`, `lib/domains/brain/tests/test_llm.cpp`,
   `app/tests/test_memory_writer.cpp`, `app/tests/test_retention.cpp`.
4. `MoodSignal` is one deterministic return-toward-baseline step for the elapsed time on the injected clock; one
   accepted user message applies it at most once, the engine clamps every component at its bound, and the same
   message twice produces the same state twice.
5. A missing row is the neutral baseline with the engine's defined starting energy, never an error; an unreadable or
   out-of-range stored row is `MOOD_STATE_INVALID` at Warn and falls back to the baseline.
6. `mood_updates_total{label}` and `mood_state_load_total` are served on `/metrics` through `ITelemetry` with the
   label enum; ARCHITECTURE § Observability and RUNTIME list them; the transition reason and the label may be logged,
   the message text never.
7. `lib/domains/brain/tests/test_mood.cpp` pins clamping at every bound, persistence across a reload, one update per
   message, determinism, the neutral baseline and the label thresholds; a storage test pins the row round trip.
8. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
9. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
10. One commit: `feat(brain): a bounded mood is persisted per chat`, deleting this task file.

## Files

1. `lib/infra/storage/src/migrations/` — the `mood_state` pair; `lib/infra/storage/src/migrator.cpp`.
2. `lib/core/include/core/storage/memory_store.hpp`, `lib/infra/storage/src/sqlite_memory_store.{hpp,cpp}` and the
   four test fakes.
3. `lib/domains/brain/include/brain/mood.hpp`, `lib/domains/brain/src/character/` (the engine),
   `lib/domains/brain/CMakeLists.txt`.
4. `lib/core/include/core/telemetry/itelemetry.hpp`, `lib/infra/telemetry/src/metrics.cpp`;
   `lib/core/include/core/error.hpp`, `lib/core/src/error.cpp`.
5. `lib/domains/brain/tests/test_mood.cpp`, `docs/MEMORY.md`, `docs/ARCHITECTURE.md`, `docs/RUNTIME.md`.

## Dependencies

- After 085; the `character/` ladder area exists from 080.

## Out of scope

- The model's `mood_delta` — task 087.
- The prompt section — task 088.
- Any mood setting: the bounds are code, not configuration.
