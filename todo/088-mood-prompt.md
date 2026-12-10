# 088 — brain: mood colours the reply prompt

**Status: decided, not implemented.**

## Why

The state matters only if it shapes the sentence she writes. [MVP Mood](mvp_mood.md) § Prompt adds a short guidance
section — one label and at most three style instructions, 300 tokens — after the memory and web sections, and mood
colours style only: it never overrides user intent, safety, facts or the approved personality.

## Acceptance Criteria

1. `PromptBudget` gains the Mood cap (300 tokens) and `PromptRequest`/`BudgetPromptBuilder` gain the mood input; the
   section is one `system` message naming the label and at most three instructions, included whole or dropped whole at
   the table's priority 7, with the cut recorded in `PromptRecord`.
2. `LlmHandler` reads the chat's state through `IMoodEngine::state` once per generation and hands it to the builder; a
   store or engine failure is one `Warn` and a prompt without the section, never a failed reply.
3. The section cannot carry facts, memory text, tool results or a persona replacement: its only inputs are the label
   and the three fixed instruction strings, and the prompt test asserts no other section's content appears in it.
4. `docs/MEMORY.md` § Prompt budget flips the Mood row from reserved to used and § Prompt describes the section;
   [ARCHITECTURE § Event Flow](../docs/ARCHITECTURE.md#event-flow) lists it among the prompt's sections.
5. `lib/domains/brain/tests/test_prompt.cpp` pins the cap, the priority, the three-instruction bound, the drop rule and
   that a missing state leaves the prompt unchanged.
6. `make test PRESET=gcc-15-debug` passes.
7. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
8. One commit: `feat(brain): mood colours the reply prompt`.
9. The same commit closes the phase: delete `todo/mvp_mood.md` and move its row in [ROADMAP](../docs/ROADMAP.md) from
   Planned to Delivered with the one-line summary.

## Files

1. `lib/domains/brain/include/brain/prompt_builder.hpp`, `lib/domains/brain/src/prompt/budget_prompt_builder.cpp`.
2. `lib/domains/brain/src/handlers/llm_handler.{hpp,cpp}`.
3. `lib/domains/brain/tests/test_prompt.cpp`, `lib/domains/brain/tests/test_llm.cpp`.
4. `docs/MEMORY.md`, `docs/ARCHITECTURE.md`, `docs/ROADMAP.md`, `todo/mvp_mood.md` (deleted).

## Dependencies

- After 127 (which runs after 087), so the approved examples already carry their mood tag.

## Out of scope

- Mood-driven scheduling or initiative: initiative is its own phase.
- A configurable instruction set: the three strings are code and are pinned by the prompt test.
