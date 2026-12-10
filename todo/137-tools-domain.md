# 137 — core,domains/tools,app: tool execution is a sibling domain

**Status: decided, not implemented.**

## Why

[MVP Tools](mvp_tools.md) makes the model call a typed tool, but the current plan keeps the registry, the argument
validation and the execution inside `brain/src/tools/`. That couples reasoning to execution and makes a later
container split a rewrite. This task draws the boundary first: Brain decides *which* tool and owns the loop; a new
`domains/tools` domain owns registration, validation, routing and execution. The contract between them is value-typed
and serializable, so a networked executor is an implementation change, not a Brain change.

## Acceptance Criteria

1. `lib/core/include/core/tools/tool.hpp` declares `ToolSpec{name, description, parameters_json}`,
   `ToolCall{id, name, arguments_json}`, `ToolResult{call_id, content, is_error}`,
   `ToolInvocation{trace_id, chat_id, sender_user_id, call, timeout}` and `ToolCatalog{version, specs}`; every struct
   is copyable and value-typed, and `ToolInvocation` starts with `trace_id` for the future bus envelope.
2. `lib/core/include/core/tools/executor.hpp` declares `core::IToolExecutor` with
   `list_tools(TraceId) -> ToolCatalog` and `execute(ToolInvocation, CancellationToken) ->
   Task<std::expected<ToolResult, Error>>`; the contract carries no registry, provider, HTTP or MCP type.
3. `lib/domains/tools` is a new static library registered by `aw_smlq_sfw__add_domain` with `DEPS core`, `aw::aw_tpl`,
   `fmt` and `PRIVATE_DEPS telemetry`, `nlohmann_json`; its `src/` is a ladder (`registry`, `validate`, `providers`,
   `executor`) checked by `aw_smlq_sfw__check_src_ladder.cmake`, and it links no other domain.
4. `tools::create_tool_executor(telemetry)` is the domain's production factory: it returns an executor with an empty
   registry (the catalog is version 0 and every `execute` is `TOOL_UNKNOWN`). The per-call deadline and the 8 KiB
   result cap live in the executor's one execution path, so every later provider inherits them; the empty registry
   exercises only the `TOOL_UNKNOWN` path, and task 093 pins the first real one.
5. `TOOL_UNKNOWN`, `TOOL_ARGUMENTS_INVALID`, `TOOL_TIMEOUT` and `TOOL_UNAVAILABLE` exist in
   `core/error.hpp`/`error.cpp`; the executor logs one line per call with the trace, the tool and the code, never the
   arguments or the result.
6. `brain::create_orchestrator` takes `std::shared_ptr<core::IToolExecutor>` and hands it to the turn pipeline
   (task 133); `app/src/wiring/graph.cpp` builds `tools::create_tool_executor` with the telemetry, keeps it in the
   `Graph` and passes it to `create_orchestrator`. The domain graph check passes: `app → tools`,
   `tools → core/infra`, and no `brain → tools` edge exists.
7. `lib/domains/tools/tests/` pins the empty catalog, an unknown tool as `TOOL_UNKNOWN` and the empty registry's
   version; the per-call deadline and the result cap are pinned by the first real tool in task 093. `app/tests/` pins
   that the graph builds with the executor injected.
8. `docs/ARCHITECTURE.md` § Module Dependencies, § Domain Boundaries and § Constructor Injection name the domain and
   the contract; `docs/ROADMAP.md`'s tree names `tools`; `make local-gate` passes.
9. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
10. One commit: `feat(core,tools,app): tool execution is a sibling domain`, deleting this task file.

## Files

1. `lib/core/include/core/tools/tool.hpp`, `lib/core/include/core/tools/executor.hpp`,
   `lib/core/include/core/error.hpp`, `lib/core/src/error.cpp`.
2. `lib/domains/tools/` — `CMakeLists.txt`, `include/tools/tool_executor.hpp`, `src/registry/`, `src/validate/`,
   `src/providers/`, `src/executor/`, `tests/`.
3. `lib/domains/brain/include/brain/orchestrator.hpp`, `brain/include/brain/turn_pipeline.hpp`,
   `brain/src/turn/turn_pipeline.cpp`, `brain/src/orchestrator/orchestrator.cpp`.
4. `app/src/wiring/graph.{hpp,cpp}` (the executor built and kept in the `Graph`), `app/src/runtime.cpp`,
   `app/CMakeLists.txt`.
5. `docs/ARCHITECTURE.md`, `docs/ROADMAP.md`.

## Dependencies

- After 090 and 133; before 091.

## Out of scope

- The native tool protocol and the bounded loop — task 091.
- The five v1 tools and the channel query provider — tasks 092 and 093.
- Media, notes and management providers — the phases that own them.
- MCP — [MVP MCP](mvp_mcp.md).
