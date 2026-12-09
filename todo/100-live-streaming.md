# 100 — llm: a reply streams, and the stream is not trusted

**Status: decided, not implemented.**

## Why

A long reply is silence until the model finishes. [MVP Live replies](mvp_live_replies.md) § Streaming transport adds
server-sent-event reading to the model's transport with deadlines that survive a slow model — and keeps the existing
validator as the only authority on what the reply is: the streamed text is never trusted as the reply.

## Acceptance Criteria

1. The transport and worker in `lib/infra/http` (moved by task 095) read server-sent events: fragmented lines,
   comment lines, the `[DONE]` sentinel and a UTF-8 sequence split across two reads are all handled, and the
   accumulated body is bounded.
2. Deadlines: the first chunk within 30 s, 20 s of silence is a timeout, 120 s total, and cancellation is checked
   between chunks; a timeout is `LLM_STREAM_TIMEOUT`.
3. `ILLMClient` gains a streaming generation whose final value is still the validated `{reply, actions, …}` object
   (tools and the mood delta included once their tasks land); the existing validator runs on the assembled stream and
   the returned `GenerateResponse` is identical to the non-streaming answer for the same content.
4. A stream failure before the first chunk is `llm_unavailable`; after it, `llm_timeout`; in both cases the caller
   sees the same `std::expected` contract as today and the non-streaming path still exists (task 102 decides when to
   use it).
5. `llm_first_token_seconds` and `reply_stream_failures_total` are served on `/metrics`; partial reply text is never
   logged at any level.
6. Every `ILLMClient` implementation and fake is updated (`LlamaClient`, the fakes in
   `lib/domains/brain/tests/brain_test.cpp` and `lib/domains/brain/tests/test_llm.cpp`, the transport fake).
7. `lib/infra/llm/tests/` pins SSE parsing (fragments, comments, `[DONE]`, split UTF-8), the first-chunk, silence and
   total deadlines, cancellation between chunks, the body bound and the validated final value.
8. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes (the worker threads).
9. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
10. One commit: `feat(llm): a reply streams, and the stream is not trusted`, deleting this task file.

## Files

1. `lib/infra/http/` — the SSE reader and its deadlines.
2. `lib/infra/llm/include/llm/llama_client.hpp`, `lib/infra/llm/src/llama_client.cpp`,
   `lib/infra/llm/src/response_validator.*` as needed.
3. `lib/core/include/core/llm/illm_client.hpp`, `lib/infra/llm/tests/`.
4. `lib/core/include/core/error.hpp`, `lib/core/src/error.cpp`; `lib/core/include/core/telemetry/itelemetry.hpp`,
   `lib/infra/telemetry/src/metrics.cpp`.
5. `docs/ARCHITECTURE.md` § Event Flow and § Observability, `docs/RUNTIME.md`.

## Dependencies

- After 099.

## Out of scope

- The provisional message and its edits — tasks 101 and 102.
- Streaming the embedding calls or the tool loop's intermediate turns: only the reply streams.
