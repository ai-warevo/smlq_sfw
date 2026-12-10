# 099 — brain: a description reaches the prompt

**Status: decided, not implemented.**

## Why

A described image is not yet an answered one. [MVP Seeing](mvp_seeing.md) § Prompt puts the description in the reply
prompt as a typed field with its provenance — `[photo]`, `[sticker]`, `[video note]` — so she answers what she sees
without a markup protocol.

## Acceptance Criteria

1. `PromptRequest` gains the burst's optional image description and its kind; the builder renders the provenance line
   and the description as a typed field, whole or dropped by the existing budget rule, and records the cut.
2. `TurnPipeline` asks the injected `IImageDescriber` before building the prompt, only for a message carrying an image
   attachment; a failed description is one `Warn` and the fixed fallback text, never a failed reply and never a retry
   loop.
3. A successful description publishes `MediaTextEvent` of task 130 with the description and the image kind, so the
   normalized text is stored beside the message and embedded for a later recall; a failed description publishes
   nothing. The publish happens before the prompt is built, and the reply never waits for the writer's embedding.
4. The description, the bytes, the file id and any path never reach a log or a metric label; the `trace_id` and the
   kind may be logged.
5. `create_orchestrator` wires the describer from the injected seams; with no describer the voice/image path is
   unreachable because the filter already refused it.
6. `lib/domains/brain/tests/test_llm.cpp` pins: a description reaches the prompt with the right provenance per kind,
   a missing description answers the fallback, a text-only prompt is byte-identical to before, and a success
   publishes exactly one `MediaTextEvent` while a failure publishes none.
7. `docs/MEMORY.md` § Prompt and [ARCHITECTURE § Event Flow](../docs/ARCHITECTURE.md#event-flow) describe the typed
   field and its provenance.
8. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
9. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
10. One commit: `feat(brain): a description reaches the prompt`.
11. The same commit closes the phase: delete `todo/mvp_seeing.md` and move its row in [ROADMAP](../docs/ROADMAP.md)
    from Planned to Delivered with the one-line summary.

## Files

1. `lib/domains/brain/include/brain/prompt_builder.hpp`, `lib/domains/brain/src/prompt/budget_prompt_builder.cpp`.
2. `lib/domains/brain/include/brain/turn_pipeline.hpp`, `lib/domains/brain/src/turn/turn_pipeline.cpp`,
   `lib/domains/brain/src/orchestrator/orchestrator.cpp`.
3. `lib/domains/brain/tests/test_llm.cpp`, `lib/domains/brain/tests/test_prompt.cpp`.
4. `docs/MEMORY.md`, `docs/ARCHITECTURE.md`, `docs/ROADMAP.md`, `todo/mvp_seeing.md` (deleted).

## Dependencies

- After 098 and 130 (130 runs in the Hearing phase, before the Seeing phase).

## Out of scope

- Storing the description as a fact: it stays a message's text, indexed by task 130, never a fact.
- Describing a contact's image: the filter's explicit opt-in is the only switch.
