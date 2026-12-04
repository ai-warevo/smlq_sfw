# 005 — Signal handler formats and writes a log line

- **Priority:** High
- **Category:** Reliability / Undefined behaviour

## Affected files & line numbers

- `app/src/app.cpp:25-30` — `on_signal` calls `tel::Info(...)` and then sets the flag.
- `app/src/app.cpp:45-46` — handler installed with `std::signal` for SIGINT and SIGTERM, never restored.
- `app/src/app.cpp:105-108` — the main loop that should own the reaction to the flag.

## Problem

`tel::Info` runs `std::format` (heap allocation), takes the spdlog sink mutexes, and performs console and file I/O. None of that is async-signal-safe. The signal is delivered to an arbitrary thread; if that thread already holds a sink mutex (the receive loop logs at `Trace`/`Debug` for every TDLib update) the handler deadlocks on a non-recursive mutex, and if the thread was inside `malloc` the heap is corrupted.

The handler also stays installed for the whole process, so a second signal cannot force termination and reaches the logger after `Logger::Shutdown()` (task 004).

## Risk

Intermittent deadlock on SIGTERM. In Docker this ends in SIGKILL after the stop timeout, so TDLib is never closed cleanly. The probability rises with the log level, which is exactly when an operator is debugging.

## Acceptance Criteria

- [x] The handler performs only async-signal-safe work: it stores to a `volatile std::sig_atomic_t` or to an atomic that is `static_assert`-ed lock-free. Alternatively signals are blocked in all threads and consumed by a dedicated `sigwait`/`signalfd` thread.
- [x] The "signal received" log line is emitted from normal thread context after the flag is observed.
- [x] A second SIGINT/SIGTERM during shutdown terminates the process immediately (default disposition restored after the first signal).
- [x] `sigaction` is used on POSIX instead of `std::signal`; the Windows path is kept working.
- [x] A test raises SIGTERM against a running `app::run` (see task 034) and asserts a clean, bounded-time exit.

## Result

The signal handler now only stores the signal number in `volatile std::sig_atomic_t`. POSIX uses `sigaction` with `SA_RESETHAND`, so a second termination signal uses the default disposition immediately; the Windows path retains `std::signal` compatibility and restores default dispositions during shutdown. Logging occurs after the polling loop observes the flag. The bounded SIGTERM integration test passes.
