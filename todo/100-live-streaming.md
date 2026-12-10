# 100 — llm: a reply streams as text

**Status: decided, not implemented.**

## Why

A long reply is silence until the model finishes. [MVP Live replies](mvp_live_replies.md) § Streaming transport adds
server-sent-event reading to the model's transport with deadlines that survive a slow model. After task 091 the reply
is plain text, so there is no JSON object to assemble: the deltas are the reply, and the assembled text is what the
handler validates and chunks.

## Acceptance Criteria

1. The transport and worker in `lib/infra/http` (moved by task 095) read server-sent events: fragmented lines,
   comment lines, the `[DONE]` sentinel and a UTF-8 sequence split across two reads are all handled, and the
   accumulated body is bounded.
2. Deadlines: the first chunk within 30 s, 20 s of silence is a timeout, 120 s total, and cancellation is checked
   between chunks; a timeout is `LLM_STREAM_TIMEOUT`.
3. `ILLMClient` gains a streaming generation — `generate_streaming(request, cancel, on_delta)` — that reports each
   plain-text delta and returns the assembled text as `std::expected<std::string, Error>`, validated as non-empty and
   at most 4,096 code points; no schema, no JSON object and no tool parsing are involved, because a tool round is
   never streamed (task 102 decides when the streaming path is used).
4. A stream failure before the first delta is `llm_unavailable`; after it, `llm_timeout`; in both cases the caller
   sees the same `std::expected` contract as today and the non-streaming path still exists. A reply cut by
   `max_tokens` is reported with `finish_reason: "length"` so the handler knows the tail is incomplete.
5. `llm_first_token_seconds` and `reply_stream_failures_total` are served on `/metrics`; partial reply text is never
   logged at any level.
6. Every `ILLMClient` implementation and fake is updated (`LlamaClient`, the fakes in
   `lib/domains/brain/tests/brain_test.cpp` and `lib/domains/brain/tests/test_turn.cpp`, the transport fake).
7. `lib/infra/llm/tests/` pins SSE parsing (fragments, comments, `[DONE]`, split UTF-8), the first-chunk, silence and
   total deadlines, cancellation between chunks, the body bound, the assembled text and the length cut.
8. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes (the worker threads).
9. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
10. One commit: `feat(llm): a reply streams as text`, deleting this task file.

## Files

1. `lib/infra/http/` — the SSE reader and its deadlines.
2. `lib/infra/llm/include/llm/llama_client.hpp`, `lib/infra/llm/src/llama_client.cpp`.
3. `lib/core/include/core/llm/illm_client.hpp`, `lib/infra/llm/tests/`.
4. `lib/core/include/core/error.hpp`, `lib/core/src/error.cpp`; `lib/core/include/core/telemetry/itelemetry.hpp`,
   `lib/infra/telemetry/src/metrics.cpp`.
5. `docs/ARCHITECTURE.md` § Event Flow and § Observability, `docs/RUNTIME.md`.

## Dependencies

- After 099.

## Out of scope

- The chunking and the delivery of the pieces — tasks 101 and 102.
- Streaming the embedding calls and the tool loop's intermediate turns: only the reply streams.
