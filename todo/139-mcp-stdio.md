# 139 — platform,infra/mcp: an MCP server speaks JSON-RPC over stdio

**Status: decided, not implemented.**

## Why

Many MCP servers are local commands, not HTTP endpoints: a child process whose stdin/stdout are the JSON-RPC channel.
This task adds the one OS primitive the application does not have yet — a long-lived child with pipes — and the stdio
half of `infra/mcp`. It stays a fail-closed stub on Win32 until a real console is exercised, the same ceiling the
other Win32 primitives declare.

## Acceptance Criteria

1. `lib/shared/platform/include/platform/child_process.hpp` declares `platform::ChildProcess` and
   `platform::spawn_process(argv, env)` — argv only, never a shell, the configured env plus `PATH` and nothing else
   from the parent, stdin/stdout pipes, a bounded stderr drain, `write`, a deadline-bounded read, `terminate` and a
   `wait` that reaps. It is a `PLATFORM_SOURCES` trio: `src/posix/child_process.cpp` (posix_spawnp + pipes + waitpid)
   and `src/win32/child_process.cpp` (a fail-closed stub with a `ponytail:` note and `make debt-check` current).
2. `lib/infra/mcp` gains a stdio transport sharing the JSON-RPC codec of task 138: newline-delimited requests and
   responses, one reader on a dedicated thread (the `HttpWorker` pattern; never the pool), a writer under a mutex,
   `initialize`/`initialized`, `tools/list`, `tools/call`, the same 2 s connect / 10 s call / 5 s list bounds.
3. The child's stderr is drained so the pipe cannot block, its bytes are counted, and its content is never logged; a
   child that exits or closes its stdout is `MCP_UNAVAILABLE`, one `Warn` names the server and the code, and the
   transport restarts it at most once a minute.
4. `mcp.servers` accepts `transport: "stdio"` with a non-empty `command` and an `args`/`env` map; the command is
   resolved through `PATH`, never through a shell; the configured env values are wiped by `app::wipe_config_secrets`
   like the HTTP headers and never logged. A missing or unstartable command is `MCP_UNAVAILABLE`, not a failed start.
5. Shutdown is ordered: the app stops the orchestrator first (the turn lane joins, so no call is in flight), then the
   MCP client, before the bus drain; the client terminates and waits for every child within one bound, and a child
   that ignores the terminate is killed; no child outlives the run.
6. `lib/shared/platform/tests/posix_test.cpp` starts a real `sh`/`cat` and pins the round trip, the terminate and the
   reap; `lib/infra/mcp/tests/` pins the framing, the deadline, a crash/restart and the shutdown against an injected
   child factory (the tests spawn nothing from the domain layer); no test hook exists on the production classes.
7. `mcp_servers_total{transport="stdio",status}` and `mcp_tool_calls_total{status}` cover the transport; no argument,
   result or env value reaches a log or a metric.
8. `docs/ARCHITECTURE.md` § Build and Test (the OS primitive), `docs/DEPENDENCIES.md` (no new requirement) and
   `docs/DEBT.md` (the Win32 stub) are updated.
9. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes (the reader thread and the pipes).
10. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
11. One commit: `feat(platform,mcp): an MCP server speaks JSON-RPC over stdio`, deleting this task file.

## Files

1. `lib/shared/platform/include/platform/child_process.hpp`, `lib/shared/platform/src/posix/child_process.cpp`,
   `lib/shared/platform/src/win32/child_process.cpp`, `lib/shared/platform/CMakeLists.txt`,
   `lib/shared/platform/tests/posix_test.cpp`, `lib/shared/platform/tests/win32_test.cpp`.
2. `lib/infra/mcp/src/stdio/`, `lib/infra/mcp/src/json_rpc/` (the shared codec), `lib/infra/mcp/tests/`,
   `lib/infra/mcp/CMakeLists.txt`.
3. `lib/core/include/core/config/mcp.hpp`, `lib/core/src/config/mcp.cpp`, `app/config.base.json`,
   `lib/core/tests/config_test.cpp`, `app/src/config_loader.cpp`.
4. `app/src/wiring/graph.{hpp,cpp}`, `app/src/runtime.cpp`.
5. `docs/ARCHITECTURE.md`, `docs/DEPENDENCIES.md`, `docs/DEBT.md`.

## Dependencies

- After 138 (the contract, the config section and the JSON-RPC codec).

## Out of scope

- The catalog merge and the MCP provider — task 140.
- A sandbox for the child beyond the argv/env rule: the owner configures the command, and the process runs with the
  bot's user; a seccomp/container boundary is a deployment decision, not a code one.
- A Windows stdio transport: the stub is fail-closed until a real console is exercised.
