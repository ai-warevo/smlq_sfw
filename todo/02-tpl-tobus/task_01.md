# Task 02: Integrate tpl and tobus

## Description

Connect the sibling repositories `../tpl` and `../tobus` to the existing CMake project. Make their real targets available to application/domain targets without creating duplicate targets or changing the repository layout.

## Context

The architecture requires `aw::tpl` for coroutines and `aw::tobus::InProcessBus` for typed event delivery. `../tobus` already depends on `aw::tpl`; inspect its CMake before wiring it.

## Read first

- `todo/01-baseline/RESULT.md`
- `CMakeLists.txt`
- `app/CMakeLists.txt`
- `lib/domain1/CMakeLists.txt`
- `cmake/aw_smlq_sfw__add_domain.cmake`
- `conan/conanfile.txt`
- `docs/PROJECT_CONTEXT.md`, decisions 7–12, **Core contracts**, and **Repo Structure**
- `docs/mvp_infra.md`, **Dependency management** and **Target Modules & Interfaces**
- `../tpl/CMakeLists.txt`
- `../tpl/src/CMakeLists.txt`
- `../tpl/include/aw/tpl/tpl.hpp`
- `../tobus/CMakeLists.txt`
- `../tobus/src/CMakeLists.txt`
- `../tobus/include/aw/tobus/event_bus.hpp`
- `../tobus/include/aw/tobus/transports/in_process_bus.hpp`

## Allowed to change

- `CMakeLists.txt`
- `cmake/**`
- `conan/**` only if a dependency pin or profile is required
- `app/CMakeLists.txt`
- `lib/*/CMakeLists.txt`
- A minimal compile-only test under an existing test target if needed

Do not change Docker, Compose, application behavior, `reference/`, or docs.

## Execution checklist

- [x] Add `../tpl` with `add_subdirectory` or an equivalent pinned fallback, without building its examples/tests.
- [x] Add `../tobus` after `tpl`, with JSON/network transports disabled for MVP.
- [x] Link only the target that needs the bus; do not link every domain by default.
- [x] Confirm target names are exactly `aw::tpl` and `aw::tobus`.
- [x] Compile a minimal use of `aw::tobus::InProcessBus`, `IEventBus::publish`, `subscribe`, and `drain()` if the existing tests do not cover it.
- [x] Run `make build PRESET=clang-22-libcxx-debug` and `make test PRESET=clang-22-libcxx-debug`.
- [x] Inspect the diff for duplicate FetchContent copies or changed target names.

## Acceptance criteria

- [x] `aw::tpl` and `aw::tobus` are real linkable targets in the project build.
- [x] Existing `app`, `lib/domain1`, and tests still build and pass.
- [x] `InProcessBus` is compiled with no optional network transport enabled.
- [x] No root `src/` or `include/smlq/` tree is created.

## Result

Integrated tpl and tobus as sibling subdirectories. Disabled all network transports. Added minimal `InProcessBus` test demonstrating publish/subscribe/drain. All 3 tests pass (domain1::greet, InProcessBus test, app::run). Lint passes. Build/test clean.

## Dependencies

- Depends on: Task 01.
- Blocks: Task 03.

## Deliverable

CMake/dependency diff plus build/test output showing the two sibling libraries are integrated.
