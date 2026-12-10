# 138 — core,infra/mcp: an MCP server speaks JSON-RPC over HTTP

**Status: decided, not implemented.**

## Why

[MVP MCP](mvp_mcp.md) needs a contract and one working transport before a catalog can exist. This task defines the
`core` MCP client, the owner-configured `mcp` section, and the HTTP/SSE transport over the shared `lib/infra/http`
worker — the first half of `infra/mcp`.

## Acceptance Criteria

1. `lib/core/include/core/mcp/mcp.hpp` declares `McpTransport{http, stdio}`,
   `McpServerConfig{name, transport, endpoint, command, args, env, headers, connect_timeout, call_timeout}`
   (the transport-specific fields are optional), `McpToolSpec{name, description, input_schema_json}`,
   `McpToolResult{content, is_error}`, `McpServerStatus{name, transport, state, revision}` and
   `core::IMcpClient` with a synchronous `servers() -> std::vector<McpServerStatus>` and the coroutines
   `list_tools(server)` and `call_tool(server, tool, arguments_json)` returning `std::expected`; no HTTP, stdio or
   JSON-RPC type is part of the contract.
2. `mcp.enabled` (false) and `mcp.servers` (name, transport, endpoint, headers, connect/call timeouts) arrive by
   [CONFIGURATION § Adding a setting](../docs/CONFIGURATION.md#adding-a-setting): unique names, `http`/`https` for the
   HTTP transport, a non-empty endpoint (the header map may be empty), and a per-server timeout in range. Header
   values are secrets: `app::wipe_config_secrets` wipes them and they are never logged, formatted into an error or put
   in a metric.
3. `lib/infra/mcp` is a new infra module (`DEPS core`, `nlohmann_json`, `fmt`; `PRIVATE_DEPS telemetry`, `http`,
   `platform`) implementing `IMcpClient` over `lib/infra/http`: JSON-RPC 2.0 ids and responses, `initialize` +
   `notifications/initialized`, `tools/list`, `tools/call`, and a JSON or SSE response body; a 2 s connect, 10 s call
   and 5 s list bound, a 1 MiB body cap, a content-type check and no redirect following.
4. A server that cannot initialise or list is `MCP_UNAVAILABLE` with one `Warn` naming the server and the code;
   `MCP_TIMEOUT`, `MCP_PROTOCOL_ERROR` and `MCP_TOOL_UNKNOWN` exist in `core/error.hpp`/`error.cpp`; no failure fails
   the process start, the channel or a reply.
5. `mcp_servers_total{transport,status="connected|failed|disabled"}`, `mcp_tool_calls_total{status}` and
   `mcp_tool_latency_seconds` are served on `/metrics`; their labels are enums, the server name is only in the log;
   no argument, result, header or env value reaches any log or metric.
6. `lib/infra/mcp/tests/` pins the request/response sequence against a scripted transport (no real socket), the SSE
   fragment handling, a malformed JSON-RPC answer, a timeout, a 5xx, a refused redirect, the body cap, and the
   redaction of a configured header; `lib/core/tests/config_test.cpp` pins the defaults and every validation rule.
7. `docs/ARCHITECTURE.md` § Domain Boundaries and § Module Dependencies name `infra/mcp`, and
   `docs/CONFIGURATION.md`, `docs/RUNTIME.md` and `docs/DEPENDENCIES.md` carry the setting, the metrics and the
   dependency note (no new Conan requirement).
8. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
9. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
10. One commit: `feat(core,mcp): an MCP server speaks JSON-RPC over HTTP`, deleting this task file.

## Files

1. `lib/core/include/core/mcp/mcp.hpp`, `lib/core/include/core/error.hpp`, `lib/core/src/error.cpp`.
2. `lib/core/include/core/config/mcp.hpp`, `lib/core/src/config/mcp.cpp`, `core/config/config.hpp`,
   `core/src/config/config.cpp`, `app/config.base.json`, `lib/core/tests/config_test.cpp`.
3. `lib/infra/mcp/` — `CMakeLists.txt`, `include/mcp/mcp_client.hpp`, `src/http/`, `src/json_rpc/`, `tests/`.
4. `lib/infra/http/` (the headers and the streaming POST it lacks), `lib/infra/http/tests/`.
5. `app/src/config_loader.cpp` (the secret wipe), `docs/ARCHITECTURE.md`, `docs/CONFIGURATION.md`,
   `docs/RUNTIME.md`, `docs/DEPENDENCIES.md`.

## Dependencies

- After 095 (the shared `infra/http`), 100 (the SSE reader) and 137 (the tool contract and domain).

## Out of scope

- The stdio transport — task 139.
- The catalog merge, namespacing and discovery — task 140.
- A network bus or a separate MCP process: the client is linked into `app` and called through `core::IMcpClient`.
