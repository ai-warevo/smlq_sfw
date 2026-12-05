# 059 — Split CMake domain helpers by responsibility

## Context

`cmake/aw_smlq_sfw__add_domain.cmake` currently owns platform-specific source selection, domain and test target registration, compiler warning flags, and layered dependency-graph validation. Keeping these responsibilities together makes changes to one part harder to review and obscures the graph guard's role in enforcing the architecture described in `docs/ARCHITECTURE.md`.

## Scope

Split the implementation into small, single-responsibility `.cmake` files for platform source selection, test registration, and domain-graph/layer cycle validation. Keep `aw_smlq_sfw__add_domain.cmake` as a thin facade that preserves the existing public CMake API, including `aw_smlq_sfw__add_domain`, `aw_smlq_sfw__warn`, and `aw_smlq_sfw__check_domain_graph`. Preserve existing behavior and diagnostics, including configure-time failure for missing platform source twins and invalid or cyclic domain edges. Update includes and callers as needed without changing how project domains declare or register targets.

## Acceptance Criteria

- [ ] `cmake/aw_smlq_sfw__add_domain.cmake` is a thin facade; platform source selection, test registration, and domain-graph/layer cycle validation live in small, single-responsibility `.cmake` files.
- [ ] The public CMake API and all existing domain call sites remain unchanged.
- [ ] Platform source selection still compiles the host's source twin and fails during configuration when the selected twin is missing.
- [ ] Domain-graph validation still rejects forbidden layer edges and dependency cycles during configuration with a `FATAL_ERROR`.
- [ ] Verify the `FATAL_ERROR` graph guard still catches a bad edge by configuring a temporary bad-edge case and confirming configuration fails for that edge; do not leave the invalid edge in the repository.
- [ ] Test registration still respects `BUILD_TESTING`, private source/include paths, private dependencies, Catch2, and each test binary's resource lock and label.
- [ ] `make gate PRESET=clang-22-libcxx-debug` passes.
- [ ] `make test PRESET=gcc-15-debug` passes.

## Deliverable

Responsibility-focused CMake helper files and a thin `aw_smlq_sfw__add_domain.cmake` facade, with the public API and its configure-time graph guard preserved.