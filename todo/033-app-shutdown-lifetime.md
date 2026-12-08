# 033 — app: shutdown owns every delivery and the run owns its stop

**Status: decided, not implemented.**

## Why

`run_configured` returns while two asynchronous things may still touch its frame: the root's `ChannelErrorEvent` subscriber captures `exit_code` and `stop_source` by reference and the root never drains after `channel->stop()`, so a terminal event published during that step is delivered after the frame is gone; and `channel->start()` is spawned detached with an error handler that captures the same locals. Separately, `config_flag` computes `argv.begin() + 1` on a public `std::span` that may be empty (UB, while `cli_text` already guards it), and the signal number is one process-global that a second `run_with_signals` clears and observes across runs.

## Acceptance Criteria

1. A final `bus->drain().wait()` after `channel->stop().wait()` (no publisher can remain once the receive thread is joined), before `run_configured` returns.
2. The `ChannelErrorEvent` handler's state moves into a `shared_ptr` (exit code and a stop pointer or callback), so no delivery dereferences a dead frame; the subscription is reset before returning. A test publishes a terminal event during shutdown and asserts the run returns without a crash and with the terminal code.
3. The start guard is spawned into a local `TaskGroup` and waited after the channel stop, so `run_configured` returns only once the guard finished; a failed start still yields `kExitFatal` and requests stop.
4. The signal number becomes part of the per-run stop source (a member or `shared_ptr` installed by `run_with_signals`, not a free global); two sequential runs do not leak a signal; a test drives it.
5. `config_flag` iterates `argv.subspan(std::min<std::size_t>(argv.size(), 1))`; a test calls `load_config` with an empty span and gets the default-path behaviour (a Warn plus validation failure), ASan/UBSan clean.
6. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`; `make asan && make tsan`.
7. One commit: `fix(app): shutdown owns every delivery and the run owns its stop`, deleting this task file.

## Files

1. `app/src/runtime.cpp`, `app/src/config_loader.cpp`.
2. `app/tests/app_test.cpp` (the runtime tests live there), `app/tests/config_loader_test.cpp`.
3. `docs/ARCHITECTURE.md` § Domain Boundaries only if the shutdown-order wording changes.

## Out of scope

The channel-side terminal race and the client guard (032; this task's final drain is the defence in depth); a per-run signal API for hosts beyond the CLI.
