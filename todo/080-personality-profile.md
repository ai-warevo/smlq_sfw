# 080 — brain: an approved profile is read, never edited

**Status: decided, not implemented.**

## Why

Today the persona is one static `llm.system_prompt`. [MVP Personality](mvp_personality.md) makes it a versioned
record with approved style examples, so a change is an approval instead of a drift. The profile is read-only from
Brain's side: an operator command writes a version, and the engine in `brain/src/character/` reads it.

## Acceptance Criteria

1. The next free migration file creates `personality_profile` and `personality_example` exactly as
   [MVP Personality](mvp_personality.md) § Schema states, with the examples' foreign key and its `down` dropping both.
2. `IMemoryStore` gains the profile's read and write surface (`current_personality()` returning the newest version
   with its examples, and `save_personality_profile(ProfileVersion, std::vector<StyleExample>)` inserting one version
   atomically); every implementation and test fake compiles — `SqliteMemoryStore` and the four fakes in
   `lib/domains/brain/tests/brain_test.cpp`, `lib/domains/brain/tests/test_llm.cpp`,
   `app/tests/test_memory_writer.cpp`, `app/tests/test_retention.cpp`.
3. `brain::IPersonalityEngine`, `ProfileVersion` and `StyleExample` are declared in
   `lib/domains/brain/include/brain/` and implemented in `brain/src/character/` (a new ladder area inserted before
   `handlers/` in `lib/domains/brain/CMakeLists.txt`); the engine exposes `system_prompt()`, `style_examples()` and
   the loaded `ProfileVersion`.
4. A missing, unreadable or malformed profile is `PERSONALITY_DATA_UNAVAILABLE` at Warn and the engine answers
   `llm.system_prompt` with no examples — the reply path never fails for it; the profile version is logged, the
   example text never.
5. `--approve-personality <path>` is an operator command in `app/src/cli.cpp`/`app/src/app.cpp`: it reads a JSON
   profile, validates it (non-empty prompt, bounded example count and length), **redacts before storage**, inserts
   version N+1 with `approved_at`, and prints one record naming the version and the example count — never the text.
6. A pure redactor unit removes phone numbers, e-mail addresses, tokens, URLs with userinfo and explicit
   `[redacted]` markers before anything reaches the table; `personality_redaction_total` counts what it removed and
   the original bytes never appear in a log or a test failure message.
7. `personality_profile_load_total{version}` and `personality_redaction_total` are served on `/metrics` and listed in
   ARCHITECTURE § Observability and RUNTIME.
8. `lib/domains/brain/tests/test_personality.cpp` and a storage test pin: the newest version wins, a missing profile
   falls back, redaction runs before the insert, and an unapproved edit is impossible (the engine has no write path).
9. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
10. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
11. One commit: `feat(storage,brain): an approved profile is read, never edited`, deleting this task file.

## Files

1. `lib/infra/storage/src/migrations/` — the personality pair; `lib/infra/storage/src/migrator.cpp`.
2. `lib/core/include/core/storage/memory_store.hpp`, `lib/infra/storage/src/sqlite_memory_store.{hpp,cpp}` and the
   four test fakes.
3. `lib/domains/brain/include/brain/personality.hpp`, `lib/domains/brain/src/character/` (engine and redactor),
   `lib/domains/brain/CMakeLists.txt`.
4. `app/src/cli.{hpp,cpp}`, `app/src/app.cpp`, `app/src/wiring/graph.{hpp,cpp}`.
5. `lib/core/include/core/error.hpp`, `lib/core/src/error.cpp`; `lib/core/include/core/telemetry/itelemetry.hpp`,
   `lib/infra/telemetry/src/metrics.cpp`.
6. `docs/MEMORY.md`, `docs/RUNTIME.md`, `docs/ARCHITECTURE.md`.

## Dependencies

- After 079 closes the previous phase.

## Out of scope

- The prompt section and the output typos — tasks 081 and 082.
- A UI for editing or approving a profile: the command is the approval.
