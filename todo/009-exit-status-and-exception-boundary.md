# 009 — `app::run` always returns 0 and has no top-level exception boundary

- **Priority:** High
- **Category:** Reliability / Process contract

## Affected files & line numbers

- `app/src/app.cpp:91-100` — a failed `channel->start()` logs `Critical`, sets the shutdown flag, and nothing records the failure; only `std::exception` is caught (`:95`).
- `app/src/app.cpp:50-56` — the bus error handler also ignores non-`std::exception` types.
- `app/src/app.cpp:120` — unconditional `return 0`.
- `app/src/app.cpp:37,57,67,87-88` — `Logger::Init` (file sink open), bus creation, `create_channel`, and `brain->start()` can throw; nothing catches.
- `app/main.cpp:5-7` — no `try`/`catch`.

## Problem

Fatal conditions end with exit status 0 ("success"), for example an unwritable TDLib directory (`std::filesystem::create_directories` throws inside `start()`). Exceptions thrown directly in `run()` — the most likely one is spdlog failing to open `smlq_sfw.log` in a read-only working directory (task 014) — escape `main` and end in `std::terminate` with no log line and no flush. Exceptions that are not derived from `std::exception` are rethrown inside the error callbacks and discarded by the library.

## Risk

Supervisors, CI smoke tests, and `make run` cannot distinguish a clean stop from a fatal start-up failure; crash diagnostics are lost.

## Acceptance Criteria

- [x] `app::run` returns `0` only after a requested shutdown; start-up failures, configuration errors, and fatal channel states return distinct non-zero codes that are documented in `README.md`.
- [x] `run()` (or `main`) wraps the whole body in `try { } catch (const std::exception&) { } catch (...) { }`, logs at `Critical`, flushes the logger, and returns non-zero.
- [x] The error callbacks at `app.cpp:50-56` and `:91-100` handle non-`std::exception` types with a `catch (...)` branch.
- [x] A test starts the app with an unwritable `TDLIB_DATABASE_DIR` and asserts a non-zero result and a `Critical` record.
