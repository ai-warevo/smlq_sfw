# 031 — channel_tg: no throw escapes the receive or prompt thread, no stop hangs

**Status: decided, not implemented.**

## Why

Three boundaries are missing, and each turns a recoverable failure into a hang or `std::terminate`:

- `start()` catches only `open()`. `subscribe_to_commands()` runs after the try; a throw (`bad_alloc`, a bus refusing the subscription) leaves `lifecycle_ == starting` while the receive thread and the client are running, and every later `stop()` blocks forever on the lifecycle predicate.
- `shutdown_step()` is called outside the receive loop's exception boundary and is not `noexcept`; its `send_tracked_request` (map insert plus client send) can throw, and an exception leaving a `std::thread` entry function terminates the process.
- `PromptThread::run` catches only the injected provider; the seam it runs next can throw from the tracker or the bus, terminating the process on the prompt thread.

`open()` also creates the TDLib client before `setup_proxy()` validates, so a failed start owns a client with no receive loop and closes it through `~ClientManager` (unbounded). `updateConnectionState` dereferences `cs.state_` with no null guard, unlike every sibling update.

## Acceptance Criteria

1. `start()`'s try covers `subscribe_to_commands()` and the transition to `running`; a throw resets the lifecycle to `idle` and rethrows, and a regression test proves a channel whose bus refuses the subscription can still be stopped and joined (no hang).
2. `shutdown_step()` runs inside the receive loop's exception boundary (or is `noexcept` with an Error log and `is_running_ = false`); a test where the client throws while the close is being sent proves `stop()` returns.
3. `PromptThread::run` wraps the seam call in `try`/`catch`, logs at Error, and keeps the thread's lifecycle intact; a test seam that throws proves the process keeps running and `stop()` returns.
4. `updateConnectionState` returns early when `cs.state_` is null.
5. `open()` parses the proxy link and decodes the DB key before creating the client; a failed start creates no client (the failing test asserts the factory was never called after a proxy or key failure).
6. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`; `make asan && make tsan` (threads and lifetime).
7. One commit: `fix(channel_tg): no throw escapes the receive or prompt thread, no stop hangs`, deleting this task file.

## Files

1. `lib/domains/channel_tg/src/channel/tg_channel.cpp`, `src/channel/tg_channel_auth.cpp`, `src/auth/prompt_thread.cpp`.
2. `lib/domains/channel_tg/tests/test_lifecycle.cpp`, `tests/test_auth_prompt.cpp`, `tests/channel_fixture.hpp`, `tests/testing.hpp`.

## Out of scope

The cross-thread `client_` ownership and the stop-completion ordering (032); unbounded joins on injected seams (a documented contract: the QR renderer, the bus and the telemetry sinks must return).
