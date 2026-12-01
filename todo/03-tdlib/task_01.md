# Task 03: Integrate TDLib

## Description

Add a reproducible TDLib dependency path to the existing project and expose the real `Td::TdStatic` target to the future Telegram Channel module. This task adds build integration only; it does not implement auth or Telegram behavior.

## Context

The reference uses `find_package(Td REQUIRED)` and links `Td::TdStatic`. Its `TdClient` demonstrates `td::ClientManager`, `receive(10)`, `send`, `getMe`, and the authorization-state calls. Production code must remain outside this task.

## Read first

- `todo/02-tpl-tobus/task_01.md`
- `CMakeLists.txt`
- `CMakePresets.json`
- `conan/conanfile.txt`
- `conan/profiles/clang-22-libcxx`
- `docker/Dockerfile.ci.clang-22-libcxx`
- `docs/PROJECT_CONTEXT.md`, decisions 1–6 and **TDLib boundary**
- `docs/mvp_infra.md`, **Dependency management** and **Docker images and fast development**
- `reference/tdlib-stub/CMakeLists.txt`
- `reference/tdlib-stub/src/CMakeLists.txt`
- `reference/tdlib-stub/include/td_client.hpp`
- `reference/tdlib-stub/src/td_client.cpp`
- `reference/tdlib-stub/src/auth_manager.cpp`

## Allowed to change

- `CMakeLists.txt`
- `cmake/**`
- `conan/**` if TDLib needs a pinned package/profile entry
- `docker/Dockerfile.ci.clang-22-libcxx`
- `docker/**` only for the TDLib build/cache layer

Do not add `TdClient`, `AuthManager`, Telegram events, or production runtime code.

## Execution checklist

- [ ] Choose one reproducible TDLib source/package version and record the pin in the build configuration.
- [ ] Prefer the existing `Td::TdStatic` contract used by the reference.
- [ ] Build TDLib with Clang 22 and libc++ when the image builds it.
- [ ] Disable unused TDLib components such as JNI unless the chosen pin requires them.
- [ ] Ensure a clean configuration either finds the installed package or builds the pinned dependency; do not silently use an arbitrary system TDLib.
- [ ] Run the project build and tests with the Clang 22/libc++ preset.
- [ ] Build or validate the CI image layer if Docker is available.
- [ ] Inspect the diff for copied reference source or unpinned `main` dependencies.

## Acceptance criteria

- [ ] A target named `Td::TdStatic` is available to the future Channel target.
- [ ] TDLib version/source is pinned and documented in build configuration.
- [ ] Existing project build/tests still pass.
- [ ] No Telegram runtime code was added.

## Dependencies

- Depends on: Task 02.
- Blocks: Task 04.

## Deliverable

TDLib CMake/image integration with reproducible target discovery and build/test evidence.
