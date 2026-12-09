# 081 — brain: the approved style reaches the prompt

**Status: decided, not implemented.**

## Why

The profile loaded in task 080 is invisible until the reply prompt carries it. [MVP Personality](mvp_personality.md)
§ Prompt gives the builder a personality section: at most five approved examples and 800 tokens inside the shared
budget, style only — mood, facts and memory are their own sections from their own phases.

## Acceptance Criteria

1. `PromptBudget` gains the Personality cap (800 tokens) and the builder emits the section at the table's priority 6:
   the profile's `system_prompt` replaces the generic persona text, and the examples follow as one `system` message
   with a bounded header — at most five examples, each whole or the section dropped, and the cut recorded in
   `PromptRecord`.
2. `LlmHandler` asks the injected `IPersonalityEngine` for the profile once per generation (never captured at
   construction), so an approved version is visible to the next reply; a missing profile leaves the prompt exactly as
   today (`llm.system_prompt`, no section).
3. The section states style only: no facts, mood, memory or tool text is copied into it, and no other section's cap
   changes.
4. `docs/MEMORY.md` § Prompt and § Prompt budget describe the section and flip the Personality row from reserved to
   used; [ARCHITECTURE § Event Flow](../docs/ARCHITECTURE.md#event-flow) names the profile as the prompt's persona
   source.
5. `lib/domains/brain/tests/test_prompt.cpp` pins the five-example bound, the 800-token cap, the priority order, the
   whole-or-dropped cut and the fallback when no profile exists.
6. `make test PRESET=gcc-15-debug` passes.
7. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
8. One commit: `feat(brain): the approved style reaches the prompt`, deleting this task file.

## Files

1. `lib/domains/brain/include/brain/prompt_builder.hpp`, `lib/domains/brain/src/prompt/budget_prompt_builder.cpp`.
2. `lib/domains/brain/src/handlers/llm_handler.{hpp,cpp}`.
3. `lib/domains/brain/tests/test_prompt.cpp`, `lib/domains/brain/tests/test_llm.cpp`.
4. `docs/MEMORY.md`, `docs/ARCHITECTURE.md`.

## Dependencies

- After 080.

## Out of scope

- Typos on the way out — task 082.
- Rebuilding the examples when a profile version changes: the approval command writes them in one version.
