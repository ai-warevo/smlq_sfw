# 099 — brain: a description reaches the prompt

**Status: decided, not implemented.**

## Why

A described image is not yet an answered one. [MVP Seeing](mvp_seeing.md) § Prompt puts the description in the reply
prompt as a typed field with its provenance — `[photo]`, `[sticker]`, `[video note]` — so she answers what she sees
without a markup protocol.

## Acceptance Criteria

1. `PromptRequest` gains the burst's optional image description and its kind; the builder renders the provenance line
   and the description as a typed field, whole or dropped by the existing budget rule, and records the cut.
2. `LlmHandler` asks the injected `IImageDescriber` before building the prompt, only for a message carrying an image
   attachment; a failed description is one `Warn` and the fixed fallback text, never a failed reply and never a retry
   loop.
3. The description, the bytes, the file id and any path never reach a log or a metric label; the `trace_id` and the
   kind may be logged.
4. `create_orchestrator` wires the describer from the injected seams; with no describer the voice/image path is
   unreachable because the filter already refused it.
5. `lib/domains/brain/tests/test_llm.cpp` pins: a description reaches the prompt with the right provenance per kind,
   a missing description answers the fallback, and a text-only prompt is byte-identical to before.
6. `docs/MEMORY.md` § Prompt and [ARCHITECTURE § Event Flow](../docs/ARCHITECTURE.md#event-flow) describe the typed
   field and its provenance.
7. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
8. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
9. One commit: `feat(brain): a description reaches the prompt`.
10. The same commit closes the phase: delete `todo/mvp_seeing.md` and move its row in [ROADMAP](../docs/ROADMAP.md)
    from Planned to Delivered with the one-line summary.

## Files

1. `lib/domains/brain/include/brain/prompt_builder.hpp`, `lib/domains/brain/src/prompt/budget_prompt_builder.cpp`.
2. `lib/domains/brain/src/handlers/llm_handler.{hpp,cpp}`, `lib/domains/brain/src/orchestrator/orchestrator.cpp`.
3. `lib/domains/brain/tests/test_llm.cpp`, `lib/domains/brain/tests/test_prompt.cpp`.
4. `docs/MEMORY.md`, `docs/ARCHITECTURE.md`, `docs/ROADMAP.md`, `todo/mvp_seeing.md` (deleted).

## Dependencies

- After 098.

## Out of scope

- Storing the description as a fact or in the conversation: it is prompt context for that turn.
- Describing a contact's image: the filter's explicit opt-in is the only switch.
