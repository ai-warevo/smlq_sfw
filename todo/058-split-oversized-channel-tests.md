# 058 — Split oversized channel test translation units

## Context

`lib/domains/channel_tg/tests/test_tg_channel.cpp` is 2,268 lines. It mixes lifecycle, authorization, prompt input, request correlation, filtering, rate limiting, shutdown, logging, and event publication scenarios. A large test translation unit makes failures harder to localize and encourages unrelated fixtures and assertions to grow together.

The production decomposition from task 056 and the stable rule IDs from task 055 provide the boundaries for this test cleanup. This task is test-only: it must preserve the real `TgChannel` facade, FakeTdClient flow, and observable behavior.

## Scope

Split `test_tg_channel.cpp` into focused test translation units organized by cohesive behavior. Keep shared fakes and fixtures in the existing test support location, or extract only narrowly shared helpers when duplication would make tests less clear. Update `lib/domains/channel_tg/CMakeLists.txt` to compile the new files and remove the monolithic source.

Review `lib/domains/brain/tests/test_orchestrator.cpp` (437 lines) and `lib/core/tests/config_test.cpp` (385 lines) during implementation; split them only if a clear responsibility boundary improves ownership. `lib/shared/qr/src/qr_code.cpp` is a 500-line cohesive production implementation and is recorded for visibility, but is not part of this test-only task.

## Acceptance Criteria

- [ ] `test_tg_channel.cpp` is replaced by focused test translation units, each with one responsibility such as lifecycle/shutdown, authentication, filtering/access, rate limiting, or outbound request correlation.
- [ ] No test changes weaken an assertion, delete a scenario, replace production behavior with a test-local copy, or add production-only test hooks.
- [ ] Tests continue to construct the real channel through `make_channel` and drive it with `testing::FakeTdClient`, injected clocks, and the existing bus drain/quiescence protocol.
- [ ] Every implemented rule test keeps an explicit reference to its `RULE-*` ID from `docs/DOMAIN_RULES.md` after the split.
- [ ] Shared test support remains under `lib/domains/channel_tg/tests/`; no test-only API is added to `include/channel_tg/`.
- [ ] The updated `channel_tg/CMakeLists.txt` lists all new test sources and removes the old monolithic source without changing domain dependencies.
- [ ] Each resulting test `.cpp` is at most 500 physical lines unless a cohesive suite has an explicit backlog rationale.
- [ ] `make quick DOMAIN=channel_tg PRESET=clang-22-libcxx-debug` passes.
- [ ] `make gate PRESET=clang-22-libcxx-debug` passes.
- [ ] `make asan PRESET=gcc-15-asan` and `make tsan PRESET=gcc-15-tsan` are run because the tests exercise threaded channel lifecycle and shutdown; host sanitizer failures are recorded explicitly.

## Dependencies

- Depends on task 055 for the domain-rule catalog and stable IDs.
- Depends on task 056 for the final private implementation boundaries.
- Task 057 records this follow-up in the governance backlog.

## Deliverable

Focused channel test translation units, updated CMake test sources, and preserved rule-linked coverage.
