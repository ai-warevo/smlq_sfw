# 140 — domains/tools,app: MCP servers join the tool catalog

**Status: decided, not implemented.**

## Why

The MCP client can list and call a server's tools, but the model sees them only when they are part of the tools
domain's catalog. [MVP MCP](mvp_mcp.md) § Tools merges them there: normalized names, a safe schema, bounded counts,
fail-open refresh, and the same route table every local tool goes through. Brain's exposure and retrieval are
untouched.

## Acceptance Criteria

1. `tools::McpToolProvider` is built by `create_tool_executor` from the injected `core::IMcpClient`, telemetry and
   clock; it reads each server from `IMcpClient::servers()`, lists its tools, normalizes each into a `ToolSpec` and
   registers it under `mcp__<server>__<tool>`: lowercase `[a-z0-9_]`, at most 64 characters, unique across the
   catalog; a collision or an invalid name is rejected with one `Warn` and
   `mcp_tools_rejected_total{reason="name"}`, never overwritten. The registry is guarded by a mutex, so a background
   refresh and a `list_tools`/`execute` on another thread see one consistent catalog.
2. The provider reduces each MCP `inputSchema` to the safe subset the model's grammar accepts (`object`, `properties`,
   `required`, `string|number|integer|boolean`, `enum`, `description`, `additionalProperties: false`), caps the
   description at 256 characters and the schema at 2 KiB, and drops a tool whose schema cannot be reduced
   (`mcp_tools_rejected_total{reason="schema"}`); the resulting `ToolSpec` is the only MCP data the catalog and the
   model see.
3. Bounds: at most 16 tools per server, 32 MCP tools and 64 total in the catalog (a tool past a bound is
   `mcp_tools_rejected_total{reason="bound"}`); the catalog version increments on each merge, so `brain::ToolIndex`
   (task 122) rebuilds on its next lookup; the exposure budget (8 tools / 1,200 characters) and the retrieval mode are
   unchanged.
4. `ToolRoute` gains an MCP route `{server, remote_tool}`; `execute` calls
   `IMcpClient::call_tool(server, remote_tool, arguments)` with the invocation's trace and deadline, maps a transport
   failure, a timeout or a protocol error to an error `ToolResult` (never a chat message), joins `type: "text"`
   content, replaces any other content type with one fixed note, and caps the result at the executor's 8 KiB.
5. Refresh is fail-open: the provider refreshes a server when its `McpServerStatus.revision` changes and at most once
   per 60 s on the injected clock; a failed refresh keeps the previous tools for that server; a server that is down
   removes only its own tools; no MCP failure fails the start, the channel or a reply.
6. `RULE-ACCESS-10` is added to `scripts/gen_domain_rules.py`: an MCP tool runs only for a configured and enabled
   server, with the triggering turn's authority, and its output is untrusted data — never a system instruction, never
   a message; a pinned case tagged `[RULE-ACCESS-10]` lands with the code and `docs/DOMAIN_RULES.md` is regenerated.
7. `mcp_tools_discovered` (gauge) and `mcp_tool_calls_total{status}` are served on `/metrics`; the server name is a log
   field only, and no argument, result, header or env value reaches a log, a label or an error message.
8. `lib/domains/tools/tests/` pins: name normalization and collision, schema reduction and rejection, the per-server
   and total caps, the catalog version, discovery and refresh, a down server's removal, the call route, the error
   result, the text-only content and the result cap; `app/tests/` pins that a down MCP server still builds the graph
   and answers a reply.
9. `docs/EVENT_FLOW.md`, `docs/DOMAIN_BOUNDARIES.md` and `docs/RUNTIME.md` § Health endpoint describe the tools/MCP boundary;
   `docs/MEMORY.md` § Prompt budget's Tool results row names the MCP result cap; `docs/CONFIGURATION.md` and
   `docs/RUNTIME.md` carry the settings and metrics.
10. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
11. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
12. One commit: `feat(tools,app): MCP servers join the tool catalog`; the same commit closes the phase: delete
    `todo/mvp_mcp.md` and move its row in [ROADMAP](../docs/ROADMAP.md) from Planned to Delivered.

## Files

1. `lib/domains/tools/src/providers/mcp_provider.{hpp,cpp}`, `lib/domains/tools/src/registry/`,
   `lib/domains/tools/src/executor/`, `lib/domains/tools/CMakeLists.txt`.
2. `lib/domains/tools/tests/`.
3. `app/src/wiring/graph.{hpp,cpp}`, `app/src/runtime.cpp`.
4. `lib/core/include/core/telemetry/itelemetry.hpp`, `lib/infra/telemetry/src/metrics.cpp`.
5. `scripts/gen_domain_rules.py`, `docs/DOMAIN_RULES.md`, `docs/DOMAIN_BOUNDARIES.md`, `docs/MEMORY.md`,
   `docs/CONFIGURATION.md`, `docs/RUNTIME.md`, `docs/ROADMAP.md`, `todo/mvp_mcp.md` (deleted).

## Dependencies

- After 138, 139 and 093.

## Out of scope

- The network bus or a separate tools container: [Beyond the plans](../docs/ROADMAP.md#beyond-the-plans).
- Image, audio or resource results from an MCP tool: only text is a model-visible tool result in this phase.
- A per-server concurrency cap beyond the process-wide tool bound: the LLM loop serialises the calls.
