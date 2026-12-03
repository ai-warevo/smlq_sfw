# 012 — Shared static random engines are used from concurrent pool threads

- **Priority:** High
- **Category:** Concurrency / Undefined behaviour

## Affected files & line numbers

- `lib/brain/src/orchestrator.cpp:68-70` — function-local `static std::mt19937 gen` and `static std::uniform_int_distribution<int> dist` inside `echo_task`.
- `lib/channel_tg/src/tg_channel.cpp:41-51` — `make_trace_id()` keeps a static `std::random_device`, `std::mt19937_64`, and distribution.
- `lib/channel_tg/src/tg_channel.cpp:521-523` — the same generator is exported for tests.

Evidence: `../tobus/src/detail/dispatcher.cpp:109-113` starts every delivery as its own eager task on the `aw::tpl` pool, and `echo_task` is itself spawned on the pool, so two messages are processed by two threads at once.

## Problem

`std::mt19937::operator()` mutates the engine state without synchronisation. Two `echo_task` coroutines running on different workers call `dist(gen)` concurrently: a data race, hence undefined behaviour. The NOLINT on line 68 hides the only diagnostic near it.

`make_trace_id()` has the same structure. It is safe today only because its single production caller is the receive thread; nothing states or enforces that invariant, and trace ids are the kind of helper that gets reused.

## Risk

Corrupted engine state, repeated or out-of-range delays, and a TSan failure as soon as sanitizers run in CI (task 029). Trace-id collisions if the second generator is ever called from the pool.

## Acceptance Criteria

- [ ] Random generation in both places is thread-safe (`thread_local` engines, or one mutex-guarded helper in a shared location).
- [ ] The delay source is injectable so tests can fix it (also needed by task 054).
- [ ] A test publishes at least 100 `MessageReceivedEvent`s concurrently and a test calls the trace-id generator from several threads; both are clean under `make tsan`.
