# 096i — e2e: memory, the prompt and retention (12 cases)

**Status: planned.**

## Why

What is stored, what the prompt is built from and what retention deletes spans the writer, the store and the prompt
builder; the cases are `drive=graph` over the real SQLite file and the scripted model.

## Acceptance Criteria

1. `app/tests/e2e/memory_test.cpp` implements `E2E-MEMORY-02..12` (01 is the 096c smoke), each tagged
   `[e2e][E2E-MEMORY-XX]`, asserting the
   `conversation_messages`/`embeddings`/`facts` predicates, the `memory_*` metrics, the prompt/recall/facts records and
   the retention delete as the catalog states.
2. The seeded histories, embedding vectors, malformed row and write lock are fixtures the case scripts; the retention
   case builds the app's `RetentionJob` over the real store with the injected clock, UTC calendar and recording
   sleeper.
3. `make e2e --only E2E-MEMORY-` runs 12 and reports 0 missing; coverage shows the domain complete and no extra ID.
4. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
5. One commit: `test(e2e): cover memory and the prompt`, deleting this task file.

## Files

1. `app/tests/e2e/memory_test.cpp`; store/prompt helpers in the support library only when two cases share them.
2. `docs/e2e/memory.md` only if a case is found wrong.

## Dependencies

- After 096c.

## Out of scope

- The facts/mood calls' model transport details — task 096j.
