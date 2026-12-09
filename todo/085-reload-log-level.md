# 085 — telemetry,app: the log level reloads, the rest needs a restart

**Status: decided, not implemented.**

## Why

`logging.level` is the second setting whose consumer can be swapped safely: it is one level setter on the logger.
[MVP Live reload](mvp_reload.md) § Reload keeps the set small on purpose and names the restart-only path in the docs,
so an operator never believes a change took effect when it did not.

## Acceptance Criteria

1. `telemetry::Logger::SetLevel(...)` (or the equivalent on the logger seam) sets the filtering level for both sinks
   atomically, and a message below it is dropped and one at or above it is written; the setter is safe to call while
   records are being written.
2. The app applies `logging.level` from the validated replacement through that setter, and a level the existing
   validator accepts is the only value applied (`INFO` in, `TRACE` later, still valid).
3. Every other changed key is logged as restart-only with its key name and the reason ("no safe apply path"), and the
   running configuration stays as it was; no value of a secret key appears in that line.
4. The reloadable table in [CONFIGURATION § Adding a setting](../docs/CONFIGURATION.md) lists `llm.system_prompt` and
   `logging.level` as reloadable, states that everything else is restart-only, and names the rule for promoting a
   setting (a consumer with a safe apply path).
5. `app/tests/` or the logger's test pins the level change taking effect and a below-level record being dropped; a
   log-capture case pins that the restart-only line names the key and not its value.
6. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes (the level is written from one thread,
   read from many).
7. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
8. One commit: `feat(telemetry,app): the log level reloads, the rest needs a restart`.
9. The same commit closes the phase: delete `todo/mvp_reload.md` and move its row in [ROADMAP](../docs/ROADMAP.md)
   from Planned to Delivered with the one-line summary.

## Files

1. `lib/infra/telemetry/include/telemetry/logger.hpp`, `lib/infra/telemetry/src/logger.cpp`.
2. `app/src/config_reload.{hpp,cpp}`, `app/src/runtime.cpp` or `app/src/wiring/graph.cpp`.
3. `docs/CONFIGURATION.md`, `docs/RUNTIME.md`, `docs/ROADMAP.md`, `todo/mvp_reload.md` (deleted).

## Dependencies

- After 084.

## Out of scope

- Reloading `logging.file` or the rotation sizes: the sink is opened once, so they stay restart-only.
- A reload of any secret or of the channel's configuration.
