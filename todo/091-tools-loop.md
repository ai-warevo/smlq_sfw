# 091 — core,llm,brain: the model may call a native tool, inside one bounded loop

**Status: decided, not implemented.**

## Why

[MVP Tools](mvp_tools.md) makes the reply a conversation with an actor: the model asks for a typed tool, Brain
executes it on the triggering chat and returns the result inside one bounded loop. This commit is the contract and
the loop — the mechanism every later phase (Hearing, Seeing, Photos, Voice, Contacts, Messages, Groups) plugs a tool
into — not the five tools themselves.

The deployed stack already speaks the protocol this commit adopts: `docker/gemma-chat-template.jinja` renders the
native `tools` preamble, an assistant turn's `<tool_call>` blocks and each `role: "tool"` result, and
`docker/compose.yml` runs `--jinja` ([DOCKER § Profiles](../docs/DOCKER.md#profiles)). `../batrak/src/app/004-tool-call/`
is the working prototype against that server. The reply therefore stops being a JSON object: a request carries either
tools or a schema, never both, so `{reply, actions}` and `response_format` retire here.

## Acceptance Criteria

1. The tool contract of task 137 (`lib/core/include/core/tools/tool.hpp`) supplies `ToolSpec`, `ToolCall`,
   `ToolResult`, `ToolCatalog` and `ToolInvocation`; `GenerateRequest` gains `tools` (the optional `response_schema`
   arrives with task 076 and keeps working), `GenerateResponse` gains `tool_calls`, and `ChatMessage` gains
   `tool_calls` and `tool_call_id` so an assistant call turn and its results can be replayed.
2. `llama_request.cpp` sends `tools`, `tool_choice: "auto"` and `parallel_tool_calls: true` when the request has
   tools and **no** `response_format`; `response_format` is sent only from `response_schema`, and never together with
   tools.
3. The reply object retires: `ReplyAction`, `ActionKind` and `GenerateResponse.actions` are deleted, the reply schema
   and `response_format` leave the reply path, and the adapter builds the replay — assistant message with
   `tool_calls`, then one `{"role": "tool", "tool_call_id": …, "content": …}` per call, in the shape the template
   renders.
4. `response_validator.cpp` accepts a text turn (non-empty `content`, at most 4,096 code points), a tool-call turn (at
   most 4 calls, each name non-empty and arguments a JSON object of at most 8 KiB), or both — the calls win and the
   text is context only — and rejects a turn with neither with `llm_invalid_response`. A missing or duplicated tool
   id is synthesized as `call_<round>_<index>`; `finish_reason: "length"` is still a cut, `"tool_calls"` is complete;
   a request with `response_schema` still validates a JSON object and returns it for the caller to parse.
5. Brain's exposure reads `core::IToolExecutor::list_tools()` (the catalog from task 137; the production set of task
   093, empty until then) and asserts that the exposed `tools` payload is at most 8 tools and 1,200 characters — the
   Task-instructions reserve of the prompt budget. This task exposes every registered tool; task 122 replaces that
   with a retrieval mode above the bound.
6. `brain::ToolRunner` inside `TurnPipeline` (the turn handler of task 134 calls it) runs generate → call
   `core::IToolExecutor::execute` for every call → append one `role: "tool"` message per call id → generate again,
   bounded by at most 4 rounds, 4 executed calls per round, 1,000 tokens (≈3,000 characters) of results in total, 10 s
   per tool and 90 s per message, with cancellation checked between rounds and between executions;
   `llm.tools.max_rounds` (4) is the only new setting.
7. Argument validation happens before execution: `TOOL_UNKNOWN`, `TOOL_ARGUMENTS_INVALID` and `TOOL_CALLS_EXCEEDED`
   are error results the model reads and can self-correct from, never a chat message; a result that exceeds the
   remaining budget is cut at a character boundary or answered with an explicit budget-exhausted error, so every call
   id is answered; the run ends with the last text reply or the fixed fallback, never nothing.
8. `llm_tool_rounds` is served on `/metrics`; the tools domain reports `tool_calls_total{tool,status}` and
   `tool_latency_seconds{tool}` with task 093. `TOOL_UNKNOWN`, `TOOL_ARGUMENTS_INVALID`, `TOOL_TIMEOUT`,
   `TOOL_UNAVAILABLE`, `TOOL_ROUNDS_EXCEEDED` and `TOOL_CALLS_EXCEEDED` exist in `core/error.hpp`/`error.cpp`; no
   tool argument, result or content ever reaches a log, and the `tool` label is a bounded enum from the catalog, never
   free text.
9. The reply contract's documents move with it: `docs/ARCHITECTURE.md` § Event Flow and § Observability describe the
   plain-text reply and the tool loop; `docs/MEMORY.md` § Prompt budget's Tool-results row names the runner's
   1,000-token/≈3,000-character ceiling; `docs/LOCAL.md`'s mock table and
   `tools/wiremock/mappings/chat-completions-*.json` speak the plain-text reply; `docs/CONFIGURATION.md`'s
   `llm.system_prompt` row, `app/config.base.json` and `core/config/llm.hpp` drop the "always reply JSON" line.
10. Every implementation and fake of `ILLMClient` compiles against the new fields, including those in
    `lib/domains/brain/tests/brain_test.cpp` and `lib/domains/brain/tests/test_turn.cpp`.
11. `lib/infra/llm/tests/llm_test.cpp` pins the tools request (tools present, no `response_format`, the assistant and
    tool replay) and the validator's text/call/both/neither/cut cases plus parallel calls;
    `lib/domains/brain/tests/test_tools.cpp` pins the round, call, result and time caps, the between-round
    cancellation, the fallback, an unknown tool, invalid arguments as a self-correctable error result and the exposed
    payload's bounds.
12. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
13. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
14. One commit: `feat(core,llm,brain): the model may call a native tool, inside one bounded loop`, deleting this task
    file.

## Files

1. `lib/core/include/core/llm/illm_client.hpp`; the tool contract itself is task 137's
   `core/tools/tool.hpp`.
2. `lib/infra/llm/src/response_validator.{hpp,cpp}`, `lib/infra/llm/src/llama_request.cpp`,
   `lib/infra/llm/tests/llm_test.cpp`.
3. `lib/domains/brain/include/brain/turn_pipeline.hpp`, `lib/domains/brain/src/turn/turn_pipeline.cpp`,
   `lib/domains/brain/src/tools/` (the runner and the exposure —
   a new ladder area inserted before `turn/`; the registry itself is the tools domain's),
   `lib/domains/brain/CMakeLists.txt`, `lib/domains/brain/include/brain/prompt_builder.hpp` (the budget note),
   `lib/domains/brain/tests/`.
4. `lib/core/include/core/error.hpp`, `lib/core/src/error.cpp`; `lib/core/include/core/config/llm.hpp`,
   `lib/core/src/config/llm.cpp`, `app/config.base.json`, `lib/core/tests/config_test.cpp`.
5. `lib/core/include/core/telemetry/itelemetry.hpp`, `lib/infra/telemetry/src/metrics.cpp`.
6. `docs/ARCHITECTURE.md`, `docs/MEMORY.md`, `docs/LOCAL.md`, `docs/CONFIGURATION.md`, `docs/RUNTIME.md`;
   `tools/wiremock/mappings/chat-completions-success.json`, `chat-completions-malformed.json`.

## Dependencies

- After 137.

## Out of scope

- The tools domain, its executor and its empty registry — task 137.
- The query seam, the query implementation and the five v1 tools — tasks 092 and 093.
- The structured side-call vehicle for Facts and Mood — task 076 adds it, and this task only keeps it working.
- Streaming a reply — task 100.
- Any state-changing tool beyond a reaction: each arrives with the phase that owns its command.
