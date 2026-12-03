# 003 — Detached echo tasks outlive the Orchestrator: use-after-free at shutdown

- **Priority:** Critical
- **Category:** Memory safety / Concurrency / Lifecycle

## Affected files & line numbers

- `lib/brain/src/orchestrator.cpp:33-40` — `echo_task` is started with the untracked `co_spawn(task, on_error)` overload.
- `lib/brain/src/orchestrator.cpp:47-51` — `stop()` only resets the subscription; it neither cancels nor waits for running tasks.
- `lib/brain/src/orchestrator.cpp:53-86` — `echo_task` is a member coroutine; after the 1.5–3.0 s sleep (`:73`) it dereferences `this->bus_` (`:82`) and logs (`:83`).
- `lib/brain/include/brain/orchestrator.hpp:22-33` — no task group, no cancellation source.
- `app/src/app.cpp:110-120` — the comment "stop Brain first (no more publishes)" is false; `brain`, `subs`, `channel`, and `bus` are destroyed at scope exit while tasks may still be asleep; `Logger::Shutdown()` runs before that (`:119`).

Evidence in dependencies:

- `../tobus/src/detail/dispatcher.cpp:109-118` — `drain()` tracks only handler deliveries; the handler returns right after `co_spawn`, so `bus->drain()` does not wait for `echo_task`.
- `../tpl/include/aw/tpl/threading/thread_pool.hpp:52-55` — the global pool's destructor "resumes pending timers immediately, drains queued work", so a sleeping `echo_task` is always resumed during process exit.

## Problem

Reproduction: send the bot a message, then press Ctrl+C within three seconds.

1. `brain->stop()` returns immediately; the echo coroutine is still suspended in `async_sleep`.
2. `channel->stop().wait()` drains the bus, which has no knowledge of the coroutine.
3. `Logger::Shutdown()` runs; `run()` returns; `brain` (the `Orchestrator`) is destroyed.
4. Either the timer fires while `~TgChannel` blocks in TDLib's close, or the pool destructor resumes the timer at exit. The coroutine then reads `this->bus_` of a destroyed object and calls the logger after shutdown (task 004).

## Risk

- Use-after-free and a null dereference during every shutdown that follows a recent message; a crash while TDLib is closing its database.
- A reply can be published after "shutdown complete", or silently lost.
- The defect grows with each later phase: LLM calls will keep tasks alive for up to 45 s.

## Acceptance Criteria

- [ ] `Orchestrator` owns an `aw::tpl::threading::tasks::TaskGroup` and spawns work with `co_spawn(group, task, on_error)`.
- [ ] `stop()` cancels in-flight sleeps (`CancellationTokenSource` + the cancellable `async_sleep` overload) and returns only after the group is empty.
- [ ] No coroutine touches `Orchestrator` members after `stop()` returns; the destructor calls `stop()` if it was not called.
- [ ] `app::run` shuts down in an order where no task can publish or log after its dependencies are gone, and the comment at `app.cpp:110-111` describes the real behaviour.
- [ ] A test publishes a `MessageReceivedEvent`, calls `stop()` immediately, destroys the orchestrator, and verifies that no `SendMessageCommand` is delivered afterwards; the test is clean under `make asan` and `make tsan`.
