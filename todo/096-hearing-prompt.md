# 096 — brain: a transcript is answered as if typed

**Status: decided, not implemented.**

## Why

A transcribed note is still only text in an adapter. [MVP Hearing](mvp_hearing.md) § Prompt puts it in the reply
prompt as a typed field with a provenance line, never as a string tag, so there is no markup protocol to escape and
the model can tell a spoken message from a typed one.

## Acceptance Criteria

1. `PromptRequest` gains an optional transcript and the attachment kind for the burst's current message; the builder
   renders it as a typed field with the provenance line `[voice note 42 s]` before the text, whole or dropped by the
   existing budget rule, and records the cut.
2. `LlmHandler` asks the injected `ITranscriber` before building the prompt, only for a message with a voice
   attachment; a failed transcription is one `Warn` and a fixed fallback text ("не расслышала, повтори?"), never a
   failed reply and never a retry loop.
3. The transcript, the audio bytes, the file id and any path never reach a log at any level or a metric label; the
   `trace_id` and the duration may be logged.
4. `create_orchestrator` wires the transcriber from the injected seams, and the handler is unchanged when no
   transcriber is configured (a voice note cannot reach it in that case — task 094 drops it).
5. `lib/domains/brain/tests/test_llm.cpp` pins: a transcript reaches the prompt with its provenance, a failed
   transcription answers the fallback, a typed message's prompt is byte-identical to before, and the reply path does
   not block on the transcriber's failure.
6. `docs/MEMORY.md` § Prompt and [ARCHITECTURE § Event Flow](../docs/ARCHITECTURE.md#event-flow) describe the typed
   field and the fallback.
7. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
8. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
9. One commit: `feat(brain): a transcript is answered as if typed`.
10. The same commit closes the phase: delete `todo/mvp_hearing.md` and move its row in [ROADMAP](../docs/ROADMAP.md)
    from Planned to Delivered with the one-line summary.

## Files

1. `lib/domains/brain/include/brain/prompt_builder.hpp`, `lib/domains/brain/src/prompt/budget_prompt_builder.cpp`.
2. `lib/domains/brain/src/handlers/llm_handler.{hpp,cpp}`, `lib/domains/brain/src/orchestrator/orchestrator.cpp`.
3. `lib/domains/brain/tests/test_llm.cpp`, `lib/domains/brain/tests/test_prompt.cpp`.
4. `docs/MEMORY.md`, `docs/ARCHITECTURE.md`, `docs/ROADMAP.md`, `todo/mvp_hearing.md` (deleted).

## Dependencies

- After 095.

## Out of scope

- A second answer path for voice: it is the same prompt and the same reply.
- Caching the transcript again in Brain: the adapter's cache is the one.
