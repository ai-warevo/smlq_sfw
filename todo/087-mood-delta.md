# 087 — llm,brain: the model may propose a bounded mood delta

**Status: decided, not implemented.**

## Why

The deterministic update of task 086 moves the state only back toward baseline; the conversation itself carries the
colour. [MVP Mood](mvp_mood.md) § Mood engine lets the reply schema carry a bounded `mood_delta` the engine validates
and clamps — the model proposes, the engine decides, so a prompt injection or a broken generation cannot write state.

## Acceptance Criteria

1. The reply schema gains an optional `mood_delta` object with three bounded numbers (valence, arousal, energy), and
   the validator in `lib/infra/llm/src/response_validator.cpp` accepts exactly that shape plus the existing
   `{reply, actions}` — any other property is still rejected, and a missing `mood_delta` is valid.
2. `GenerateResponse` carries the parsed delta; `LlmHandler` hands it to `IMoodEngine::update` once per reply, after
   the reply is published, and the engine clamps it at the state's bounds before persisting.
3. The model never writes state directly: an out-of-range, wrong-typed or extra field is one `Warn` and one
   `facts`-style rejection counter for mood (`mood_updates_total` with the error status), and the reply is delivered
   unchanged.
4. A proactive intent's generation (task 090 when it lands) uses the same schema and the same clamp; no second path.
5. `lib/domains/brain/tests/test_mood.cpp` and `lib/infra/llm/tests/llm_test.cpp` pin: a valid delta moves the state,
   an over-range delta is clamped, a malformed one is rejected without changing state, and the reply is always
   delivered.
6. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
7. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
8. One commit: `feat(llm,brain): the model may propose a bounded mood delta`, deleting this task file.

## Files

1. `lib/core/include/core/llm/illm_client.hpp` (the delta struct and `GenerateResponse` field).
2. `lib/infra/llm/src/response_validator.{hpp,cpp}`, `lib/infra/llm/src/llama_request.cpp` (the schema sent),
   `lib/infra/llm/tests/llm_test.cpp`.
3. `lib/domains/brain/include/brain/mood.hpp`, `lib/domains/brain/src/handlers/llm_handler.{hpp,cpp}`, the mood
   engine implementation.
4. `lib/domains/brain/tests/test_mood.cpp`.

## Dependencies

- After 086.

## Out of scope

- The prompt section — task 088.
- Letting the model choose a label or an emotion taxonomy: it proposes deltas only.
