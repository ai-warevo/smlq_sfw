# 091 — core,llm,brain: the model may call a tool, inside one bounded loop

**Status: decided, not implemented.**

## Why

[MVP Tools](mvp_tools.md) makes the reply a conversation with an actor: the model asks for a typed tool, Brain
executes it on the triggering chat and returns the result inside one bounded loop. This commit is the contract and
the loop — the mechanism every later phase (Hearing, Seeing, Photos, Voice, Contacts, Messages, Groups) plugs a tool
into — not the five tools themselves.

## Acceptance Criteria

1. `lib/core/include/core/llm/tool.hpp` declares `ToolSpec{name, description, json_schema}`,
   `ToolCall{id, name, arguments_json}` and `ToolResult{call_id, content, is_error}`; `GenerateRequest` gains
   `tools` and `GenerateResponse` gains `tool_calls`, with `TraceId` first on every new event-like struct that needs
   it.
2. The reply schema is extended, never replaced: a turn is exactly one non-empty `reply` or one `tool_calls` array,
   the final turn of a conversation must carry the reply, and the validator rejects anything else with the existing
   `llm_invalid_response` code.
3. The tool catalog is injected as one bounded system block built from the registry (at most 8 tools and 1,200
   characters); native OpenAI `tools` is not assumed and the catalog is not compiled from free text.
4. `brain::ToolRunner` inside `LlmHandler::handle` runs generate → execute → append → generate again, bounded by at
   most 4 rounds, 4 calls per round, 4,000 characters of results in total, 10 s per tool and 90 s per message, with
   cancellation checked between rounds; `llm.tools.max_rounds` (4) is the only new setting.
5. The tool results section uses the budget table's Tool results cap (1,000 tokens) at priority 2; a failing tool is
   an error result for the model, never a chat message; exhausting the bounds publishes the last reply or the fixed
   fallback, never nothing.
6. `llm_tool_rounds` is served on `/metrics`; `TOOL_UNKNOWN`, `TOOL_ARGUMENTS_INVALID`, `TOOL_TIMEOUT`,
   `TOOL_UNAVAILABLE` and `TOOL_ROUNDS_EXCEEDED` exist in `core/error.hpp`/`error.cpp`; no tool arguments, results
   or content ever reach a log.
7. Every implementation and fake of `ILLMClient` compiles against the new request/response fields, including those in
   `lib/domains/brain/tests/brain_test.cpp` and `lib/domains/brain/tests/test_llm.cpp`.
8. `lib/infra/llm/tests/llm_test.cpp` pins the either/or schema, `lib/domains/brain/tests/test_tools.cpp` pins the
   round, call, result and time caps, the between-round cancellation and the fallback.
9. `docs/MEMORY.md` § Prompt budget flips the Tool results row from reserved to used, and ARCHITECTURE § Event Flow
   describes the loop.
10. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
11. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
12. One commit: `feat(core,llm,brain): the model may call a tool, inside one bounded loop`, deleting this task file.

## Files

1. `lib/core/include/core/llm/tool.hpp`, `lib/core/include/core/llm/illm_client.hpp`.
2. `lib/infra/llm/src/response_validator.{hpp,cpp}`, `lib/infra/llm/src/llama_request.cpp`,
   `lib/infra/llm/tests/llm_test.cpp`.
3. `lib/domains/brain/src/handlers/llm_handler.{hpp,cpp}`, `lib/domains/brain/src/prompt/budget_prompt_builder.cpp`,
   `brain/include/brain/prompt_builder.hpp`, `lib/domains/brain/tests/`.
4. `lib/core/include/core/error.hpp`, `lib/core/src/error.cpp`; `lib/core/include/core/config/llm.hpp`,
   `lib/core/src/config/llm.cpp`, `config.json.example`, `lib/core/tests/config_test.cpp`.
5. `lib/core/include/core/telemetry/itelemetry.hpp`, `lib/infra/telemetry/src/metrics.cpp`.
6. `docs/MEMORY.md`, `docs/ARCHITECTURE.md`, `docs/RUNTIME.md`.

## Dependencies

- After 090.

## Out of scope

- The query seam, the query implementation and the five v1 tools — tasks 092 and 093.
- Any state-changing tool beyond a reaction: each arrives with the phase that owns its command.
