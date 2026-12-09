# 087 — brain,llm: the model may propose a bounded mood delta

**Status: decided, not implemented.**

## Why

The deterministic update of task 086 moves the state only back toward baseline; the conversation itself carries the
colour. [MVP Mood](mvp_mood.md) § Mood engine adds one small schema-constrained call after the reply that proposes
a bounded `mood_delta` the engine validates and clamps — the model proposes, the engine decides, so a prompt
injection or a broken generation cannot write state. The call rides the `GenerateRequest.response_schema` vehicle of
task 076, not the reply: after task 091 a reply request carries tools and no schema, so a structured side call is its
own request.

## Acceptance Criteria

1. After the reply is published (after the Facts tail when both run), `LlmHandler` makes one extra bounded `generate`
   call with `GenerateRequest.response_schema` set to `{valence_delta, arousal_delta, energy_delta}` — three bounded
   numbers, no tools, at most 64 output tokens, a 10 s deadline and no retry — through the same `ILLMClient` it
   already holds; the adapter sends it as `response_format` and returns a JSON object the handler parses.
2. The handler parses the answer into the delta and `LlmHandler` hands it to `IMoodEngine::update` once per reply,
   after the reply is published, and the engine clamps it at the state's bounds before persisting.
3. The model never writes state directly: an out-of-range, wrong-typed or extra field is one `Warn` and one
   `mood_updates_total` increment with the error status, and the reply is delivered unchanged; a failed or cancelled
   side call is the same one line and changes nothing.
4. A proactive intent's generation (task 090) uses the same side call and the same clamp; no second path.
5. `lib/domains/brain/tests/test_mood.cpp` and `lib/infra/llm/tests/llm_test.cpp` pin: the request carries the mood
   schema under `response_format` and no tools, a valid delta moves the state, an over-range delta is clamped, a
   malformed one is rejected without changing state, and the reply is always delivered.
6. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
7. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
8. One commit: `feat(brain,llm): the model may propose a bounded mood delta`, deleting this task file.

## Files

1. `lib/domains/brain/include/brain/mood.hpp` (the delta and the engine seam), the mood engine implementation in
   `lib/domains/brain/src/character/`.
2. `lib/domains/brain/src/handlers/llm_handler.{hpp,cpp}` — the side call, its parse and the engine hand-off.
3. `lib/domains/brain/tests/test_mood.cpp`, `lib/domains/brain/tests/test_llm.cpp`.
4. `lib/infra/llm/tests/llm_test.cpp` (the schema request; the vehicle itself arrives with task 076).

## Dependencies

- After 086; the `response_schema` side-call vehicle arrives with 076.

## Out of scope

- The prompt section — task 088.
- Letting the model choose a label or an emotion taxonomy: it proposes deltas only.
- A tool-based delta: the loop of task 091 does not exist yet, and the side call serves both before and after it.
