# 057 — Enforce domain-rule governance and reduce oversized C++ files

## Context

The repository currently has no binding rule catalog or explicit production-file ceiling. The measured inventory is 91 tracked `.cpp`/`.hpp` files under `lib/` and `app/`, totaling 11,108 physical lines. The largest files are `lib/domains/channel_tg/src/tg_channel.cpp` (1,818 lines), `lib/domains/channel_tg/tests/test_tg_channel.cpp` (2,268 lines), `lib/domains/brain/tests/test_orchestrator.cpp` (437 lines), `lib/core/tests/config_test.cpp` (385 lines), and `lib/shared/qr/src/qr_code.cpp` (500 lines).

Task 056 addresses the production God Object. This task makes the resulting architecture and rule catalog durable for future agents and creates follow-up backlog work for oversized test translation units. It must not weaken existing domain-boundary, constructor-injection, TDLib-threading, or test requirements.

## Scope

Update `AGENTS.md` to bind `docs/DOMAIN_RULES.md`, prohibit production God Objects, set a concrete production `.cpp` ceiling of 500 physical lines, and require every implemented domain rule to have a Catch2 test referencing its stable rule ID. Add an atomic backlog task for splitting oversized test files without changing behavior. Keep the 500-line `qr_code.cpp` item as a review boundary, not an automatic refactor target.

## Acceptance Criteria

- [ ] `AGENTS.md` states that `docs/DOMAIN_RULES.md` is binding for business behavior and that no cataloged rule may change without an explicit task describing the rule change.
- [ ] `AGENTS.md` sets a 500 physical-line ceiling for production `.cpp` files and requires each production implementation unit to have one cohesive responsibility; exceptions require an explicit backlog task and rationale.
- [ ] `AGENTS.md` requires every implemented `RULE-*` entry to be covered by a Catch2 test that references the same stable rule ID, and requires new rules to update the catalog and tests in the same task.
- [ ] The governance text preserves existing requirements for domain dependency direction, constructor injection, TDLib isolation/threading, secret handling, and sanitizer checks.
- [ ] A separate atomic todo item is created for splitting `lib/domains/channel_tg/tests/test_tg_channel.cpp` (2,268 lines) into focused test translation units while preserving FakeTdClient coverage and rule-ID references. The follow-up item is `todo/058-split-oversized-channel-tests.md`.
- [ ] The oversized-test todo records the measured sizes and acceptance criteria for any additional test file selected for cleanup; it does not require arbitrary splitting of cohesive production code at or below the 500-line ceiling.
- [ ] The inventory in the todo item identifies `lib/domains/brain/tests/test_orchestrator.cpp` (437 lines), `lib/core/tests/config_test.cpp` (385 lines), and `lib/shared/qr/src/qr_code.cpp` (500 lines) accurately and explains which are below, at, or above the chosen ceiling.
- [ ] `make gate PRESET=clang-22-libcxx-debug` passes after the governance and backlog-only changes.

## Dependencies

- Depends on task 055 for the rule catalog path and stable-ID convention.
- Depends on task 056 for the final production-file decomposition and measured post-refactor line counts.

## Deliverable

Updated `AGENTS.md` governance rules and a separate atomic backlog item for oversized test-file decomposition, with no source implementation changes in this task.
