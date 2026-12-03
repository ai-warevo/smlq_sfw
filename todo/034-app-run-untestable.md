# 034 — `app::run` cannot be tested

- **Priority:** Medium
- **Category:** Testability / Composition root

## Affected files & line numbers

- `app/src/app.cpp:23-32` — file-scope `g_shutdown_requested` and the signal handler.
- `app/src/app.cpp:36-121` — one function: logger init, environment, signal installation, bus, real TDLib channel, wiring, poll loop, shutdown.
- `app/tests/app_test.cpp:13-17` — states that `run` is not tested.
- `Makefile:28` — `app/main.cpp` is excluded from coverage; `app.cpp` is counted and uncovered.

## Problem

The composition root holds the logic with the highest defect density found in this audit (shutdown order, subscriptions capturing `channel` by reference, exit code, signal handling), and none of it is executed by a test: `run` takes no dependencies, always builds a real TDLib channel, and can be stopped only by a process signal.

## Risk

Regressions in start-up and shutdown are found only by manual runs against a real Telegram account.

## Acceptance Criteria

- [ ] `run` is split into: load configuration; build the object graph from a configuration and a channel factory; run until a stop source fires; shut down.
- [ ] The stop source is injectable (signal-driven in production, manually triggered in tests).
- [ ] Tests with a fake `IChannel`: a `SendMessageCommand` on the bus reaches `IChannel::send`; `SendTypingCommand` reaches `send_typing`; a stop request calls brain stop before channel stop; a throwing `start()` yields a non-zero result.
- [ ] `app.cpp` line coverage is at least the repository gate.
