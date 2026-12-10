# 127 — storage,brain: style examples are chosen by mood

**Status: decided, not implemented.**

## Why

Five approved examples anchor the voice, but the same five cannot serve a sad, a neutral and a playful turn; the
personality section is the strongest style lever and it is blind to the mood section that follows it. The idea's
few-shot retrieval reduces to a tag: a small approved bank, each example labelled by the mood label the engine already
derives, is enough — no embedding call on the reply path.

## Acceptance Criteria

1. `core::StyleExample` gains `std::string mood` (empty means any mood; otherwise exactly `sad`, `neutral` or
   `happy`). The next free migration adds `mood TEXT NOT NULL DEFAULT ''` to `personality_example`, and its `down`
   drops the column.
2. `--approve-personality` accepts an example as a string (untagged, as today) or as an object `{text, mood}`; a mood
   outside the three labels or empty is a validation failure that writes nothing. The text validation and redaction
   are unchanged; the stored-example cap rises to `kMaxStoredStyleExamples = 30`, because the bank must cover three
   moods, while the prompt still carries at most `kMaxStyleExamples = 5`.
3. `IMemoryStore::current_personality` reads the tag and returns it with the example; `save_personality_profile`
   writes it in the same transaction as the version.
4. `brain::IPersonalityEngine` gains `style_examples(MoodLabel)`, where `MoodLabel` is the enum task 086 declares;
   it returns, in order, examples whose tag equals the label, then untagged examples, then the rest, at most five.
   A missing profile, a failed read or a profile this build cannot parse keeps the existing fallback
   (`llm.system_prompt`, no examples).
5. `LlmHandler` reads the chat's mood state once per generation through `IMoodEngine` (tasks 086/087) and passes its
   label to the engine; the personality section's 800-token cap, priority 6, whole-example cut and `PromptRecord`
   fields are unchanged. The prompt test pins that a sad label reaches the prompt with the sad example first.
6. `docs/MEMORY.md` § Personality; `lib/domains/brain/tests/test_personality*.cpp`,
   `lib/infra/storage/tests/personality_store_test.cpp` and `app/tests/test_approve_personality.cpp` pin the tag
   round trip, the selection order, the fallback, the raised stored cap and every approval refusal.
7. `make test PRESET=gcc-15-debug` passes.
8. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
9. One commit: `feat(storage,brain): style examples are chosen by mood`, deleting this task file.
10. This task does not close the Mood phase; task 088 does.

## Files

1. `lib/core/include/core/storage/memory_store.hpp`.
2. `lib/infra/storage/src/sqlite_personality_store.cpp`, the migration,
   `lib/infra/storage/tests/personality_store_test.cpp`.
3. `lib/domains/brain/include/brain/personality.hpp`,
   `lib/domains/brain/src/character/personality_engine.cpp`.
4. `lib/domains/brain/src/handlers/llm_handler.cpp`, the personality prompt test.
5. `app/src/personality.cpp`, `app/tests/test_approve_personality.cpp`.
6. `docs/MEMORY.md`, `todo/088-mood-prompt.md` (dependency only).

## Dependencies

- After 087; before 088, which closes the phase.

## Out of scope

- Embedding retrieval of examples: a tag is the retrieval key and the bank is small.
- A per-contact example bank or a mood-tag editor.
- A setting for the bank size: the cap is code.
