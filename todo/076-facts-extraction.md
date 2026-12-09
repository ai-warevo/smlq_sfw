# 076 — brain: a reply is followed by a bounded fact extraction

**Status: decided, not implemented.**

## Why

A fact must come from what the husband wrote, not from what the model invented in a reply, and it must cost the
reply nothing. [MVP Facts](mvp_facts.md) § Extraction puts the call after the reply: one extra bounded generation on
the same client with a strict schema, carried by `GenerateRequest.response_schema` — no tools, a `response_format`
of its own. It runs as the tail of `LlmHandler`'s own `handle_batch`, after the
`SendMessageCommand` is published, so the reply is never delayed; the one lane is held for the extraction's short
bound (10 s), and a second runner would need a `MessageSentEvent` the runner cannot key on.

## Acceptance Criteria

1. After `LlmHandler` publishes the reply for a burst, and only once per burst, it makes one extra `generate` call
   with `GenerateRequest.response_schema` set to `{facts: [{key, value, confidence}]}` and no tools (at most three
   facts, bounded key and value, confidence in 0..1), a 10 s deadline and at most one retry, through the same
   `ILLMClient` it already holds; the adapter sends that schema under `response_format`, checks that the answer is a
   JSON object and hands the text back for the handler to parse and range-check.
2. The extraction reads the burst `LlmHandler` already has (no store read, no second subscription) and is skipped for
   a contact's chat unless `facts.extract_contacts` is true; `husband_user_id` and the two options reach the handler
   through `create_orchestrator`, which already owns the config.
3. A malformed, over-long, unknown or out-of-range answer is one `Warn` and one `facts_rejected_total` increment; the
   reply already published is untouched, nothing is retried in a loop, and shutdown cancels the call.
4. Accepted facts go through `IMemoryStore::upsert_fact` and one `facts_written_total` increment per written fact; the
   `FACT_CONFIDENCE_INVALID` path of task 075 is reused, never re-implemented.
5. The new `facts` config section (`enabled` true, `extract_contacts` false) is added by the documented procedure in
   [CONFIGURATION § Adding a setting](../docs/CONFIGURATION.md): its header and source under `lib/core/…/config/`,
   the `Config` field, `config.json.example`, the CONFIGURATION row and the default in `config_test.cpp`.
6. `facts_written_total` and `facts_rejected_total` are served on `/metrics` through `ITelemetry` and listed in
   [ARCHITECTURE § Observability](../docs/ARCHITECTURE.md#observability) and [RUNTIME](../docs/RUNTIME.md); a fact's
   key may be logged at Debug, its value never, and the reply/prompt content never reaches a log or a metric label.
7. `lib/domains/brain/tests/test_llm.cpp` (or a new `test_facts.cpp`) pins: a valid extraction is stored, a
   malformed one is counted and the reply is unchanged, a contact produces none unless the option is set, and a
   fourth fact or a bad confidence is rejected.
8. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes (the handler's new await is on the lane
   and must cancel cleanly).
9. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
10. One commit: `feat(brain): a reply is followed by a bounded fact extraction`, deleting this task file.

## Files

1. `lib/domains/brain/src/handlers/llm_handler.{hpp,cpp}` — the tail call and its bound.
2. `lib/core/include/core/llm/illm_client.hpp` (the optional `response_schema`), `lib/infra/llm/src/llama_request.cpp`
   (the schema as `response_format`), `lib/infra/llm/src/response_validator.{hpp,cpp}` (a schema answer is a JSON
   object, not the reply shape), `lib/infra/llm/tests/llm_test.cpp`.
3. `lib/domains/brain/src/orchestrator/orchestrator.cpp` — the facts options into the handler.
4. `lib/core/include/core/config/facts.hpp`, `lib/core/src/config/facts.cpp`, `lib/core/include/core/config/config.hpp`,
   `lib/core/src/config/config.cpp`, `lib/core/src/config/sections.hpp`, `config.json.example`,
   `lib/core/tests/config_test.cpp`.
5. `lib/core/include/core/error.hpp`, `lib/core/src/error.cpp`; `lib/core/include/core/telemetry/itelemetry.hpp`,
   `lib/infra/telemetry/src/metrics.cpp`.
6. `docs/CONFIGURATION.md`, `docs/ARCHITECTURE.md`, `docs/RUNTIME.md`.

## Dependencies

- After 075 (the store surface).

## Out of scope

- The prompt section and the confidence floor — task 077.
- Extracting facts from a contact's message by default: the option is the explicit opt-in.
