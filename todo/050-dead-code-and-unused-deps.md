# 050 — Unused includes, functions, and dependencies

- **Priority:** Low
- **Category:** Maintainability / Build hygiene

## Affected files & line numbers

- `conan/conanfile.py:16` — `nlohmann_json/3.12.0` is required; no CMake file calls `find_package(nlohmann_json)` and no source includes it.
- `CMakeLists.txt:21` — `find_package(ZLIB REQUIRED)`; no target links `ZLIB::ZLIB`.
- `lib/telemetry/CMakeLists.txt:7,9` — depends on `smlq_sfw::core` and `fmt::fmt`; `logger.hpp` / `logger.cpp` include neither.
- `lib/net/CMakeLists.txt:7` / `lib/net/include/net/http_client.hpp:4` — `core/types.hpp` included and unused.
- `lib/channel_tg/src/tg_channel.cpp:15` — `<algorithm>` unused.
- `lib/core/src/error.cpp:3` — `<array>` unused; `lib/core/include/core/error.hpp:7` — `<system_error>` unused; `error.hpp` uses `std::move` without `<utility>`.
- `lib/brain/tests/test_orchestrator.cpp:17-24` — `capture_event` is never called; `:11` `<chrono>` unused.
- `app/src/app.cpp:36`, `app/include/app/app.hpp:7`, `app/main.cpp:6` — `argc` and `argv` are passed and ignored.
- `lib/brain/include/brain/orchestrator.hpp:22` — `~Orchestrator() = default;` restates the default.
- `.gitattributes:4` — rule for `/templates/**`, a directory that does not exist.
- `.gitignore:56-61` — comment refers to `aw_project_config`, which this repository does not use.

## Problem

Each item is small; together they misstate the dependency graph (a JSON library and a `telemetry → core` edge that do not exist in code) and lengthen dependency resolution and builds.

## Risk

Readers and tools infer couplings that are not real; unused packages still have to be fetched, built, and audited.

## Acceptance Criteria

- [ ] Every listed include, function, parameter, and dependency is removed, or a use is added in the same change.
- [ ] `lib/telemetry` builds with `spdlog` as its only dependency (plus the formatting library chosen in task 047).
- [ ] A clean configure, build, and test pass on all presets after the removals.
