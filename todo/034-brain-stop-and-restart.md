# 034 — brain: stopping, restarting and cancelling leave no state behind

**Status: decided, not implemented.**

## Why

`Orchestrator::stop` clears `started_` before it does the work; if `cancel_.cancel()` rethrows a callback exception or a `wait()` throws, the destructor's `stop()` sees `started_ == false`, returns, and the task group, runners and handlers are destroyed under live lane coroutines (and a throw from the implicitly `noexcept` destructor terminates). In `HandlerRunner`, the message whose handler was cancelled is never decremented from `inflight_`, `release()` leaves the waiting-chats gauge stale, a `start()` after `stop()` re-subscribes while `stopping_` and the cancelled token stay set (every delivery is silently dropped), and a failed `co_spawn` leaves `lane_running_` true with no lane. The handlers' "never publish after cancel" comment is also not true: the check and the publish are not atomic.

## Acceptance Criteria

1. `Orchestrator::stop` clears `started_` only after the stop sequence and guarantees `tasks_.wait()` runs through a scope guard; a test whose cancellation callback throws still joins and does not terminate.
2. The cancelling message is decremented from `inflight_` before the lane returns, and `release()` sets the waiting gauge to 0; a test asserts a stopped runner's counters are consistent (and a restarted runner's cap is intact).
3. `HandlerRunner::start()` after `stop()` is refused with an Error log and does not subscribe; `HandlerBase`'s doc says stop is terminal for a runner, and the orchestrator's `start()` after `stop()` is explicit about the same. A test pins the refusal.
4. If `co_spawn` throws, `lane_running_` is reset and the queued message released before the exception is reported; the path is covered by a comment naming the failure mode (or a test if the seam can be driven).
5. `LlmHandler`/`EchoHandler` re-check cancellation immediately before `publish`, and the comment states the residual window (a stop landing between the check and the publish still delivers one command, which the root drains); no test can make that atomic without a publisher gate, so the comment is the contract.
6. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`; `make tsan`.
7. One commit: `fix(brain): stopping, restarting and cancelling leave no state behind`, deleting this task file.

## Files

1. `lib/domains/brain/include/brain/handler.hpp`, `lib/domains/brain/include/brain/orchestrator.hpp`, `lib/domains/brain/src/orchestrator.cpp`, `src/llm_handler.cpp`, `src/echo_handler.cpp`.
2. `lib/domains/brain/tests/test_orchestrator.cpp`, `tests/test_llm.cpp`, `tests/test_echo.cpp`, `tests/testing.hpp`.
3. `docs/ARCHITECTURE.md` only where the handler/stop contract is stated.

## Out of scope

Cancelling a running `curl` call (the transport's own timeout is the bound); a second attention lane.
