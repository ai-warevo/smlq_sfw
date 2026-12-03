# 047 — The logger is built on `std::format`, which `AGENTS.md` prohibits

- **Priority:** Low
- **Category:** Conventions / Consistency

## Affected files & line numbers

- `lib/telemetry/include/telemetry/logger.hpp:5` — `#include <format>`.
- `lib/telemetry/include/telemetry/logger.hpp:24-27` — `std::format_string<Args...>` and `std::format(...)`.
- `lib/telemetry/include/telemetry/logger.hpp:56-67` — deduction guides on `std::format_string`.
- `AGENTS.md:66-82` — "Always use `fmt::format` … Do not use `std::format(...)`".
- `docs/ARCHITECTURE.md:186` — "spdlog with C++23 std::format".
- `lib/telemetry/CMakeLists.txt:9` — links `fmt::fmt`, which the module does not include.

## Problem

Every log statement in the repository is formatted with `std::format`, the function the conventions forbid, while message construction elsewhere uses `fmt::format`. A type needs two formatter specialisations (`std::formatter` and `fmt::formatter`) to be usable both in a log line and in a built string, and the two libraries differ in supported format specs. `std::format` can also throw, and log calls sit in destructors (`tg_channel.cpp:69`).

## Risk

Inconsistent formatting rules, duplicated formatter work for every domain type (for example the strong ids of task 042), and a possible throw from a logging call.

## Acceptance Criteria

- [ ] One formatting library is used for logging and for string construction; `AGENTS.md` and `docs/ARCHITECTURE.md` state the same one.
- [ ] If `fmt` is chosen: `Log` takes `fmt::format_string<Args...>`; call sites compile unchanged.
- [ ] A log call never propagates an exception; a formatting failure is reported on stderr.
- [ ] A test logs a user-defined type through its single formatter specialisation.
