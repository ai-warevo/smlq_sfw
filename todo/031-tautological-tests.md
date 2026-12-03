# 031 — A large share of the test suite asserts nothing about production code

- **Priority:** Medium
- **Category:** Testing

## Affected files & line numbers

- `lib/channel_tg/tests/test_message_filter.cpp:13-23` — `is_valid_trace_id` and `chat_in_allowlist` are defined in the test file; `:27-52` test those local copies. The "empty allowlist accepts all" rule exists nowhere in production (`TelegramConfig::allowed_chats` is unused).
- `lib/channel_tg/tests/test_message_filter.cpp:48-52` — `REQUIRE(100LL > 0)`.
- `lib/channel_tg/tests/test_message_filter.cpp:54-77` — test struct copy and `std::optional` assignment.
- `lib/channel_tg/tests/channel_tg_test.cpp:8-15` — named "factory creates channel"; asserts `cfg.api_id == 94575` after assigning it.
- `lib/brain/tests/brain_test.cpp:7-9` — `SUCCEED()`.
- `lib/brain/tests/test_orchestrator.cpp:28-36` — `REQUIRE(true)`; `:38-93` test `InProcessBus`, not `Orchestrator`; `:17-24` unused helper.
- `app/tests/app_test.cpp:19-38` — tests `InProcessBus`.
- `lib/llm/tests/llm_test.cpp:7-10`, `lib/storage/tests/storage_test.cpp:7-10`, `lib/net/tests/net_test.cpp:7-10` — null-pointer and "compiles" checks.
- `lib/core/tests/core_test.cpp:13-23` — assigns integers and compares them.
- `lib/channel_tg/tests/test_tg_channel.cpp:206-213`, `:223-227`, `:232-235`, `:245-252`, `:255-281` — sections ending in `SUCCEED()` with no observable assertion.
- `.github/workflows/on_pr__main.yml:44` — coverage gate 42 % while `coverage.xml` reports about 72 % line coverage.

## Problem

These tests pass regardless of what the production code does. They inflate the test count quoted in `docs/ARCHITECTURE.md:179`, re-test a dependency (`tobus`) that has its own suite, and in one case document a filter rule that contradicts the real one. The coverage gate sits far below the current value, so coverage can drop by 30 points unnoticed.

## Risk

False confidence: the suite is green while the defects in tasks 001–003, 012, and 019 exist. Reviewers cannot tell real tests from placeholders.

## Acceptance Criteria

- [ ] Every listed test is deleted or rewritten to call production code and assert an observable result.
- [ ] No test file defines a copy of production logic.
- [ ] No test case consists solely of `SUCCEED()` / `REQUIRE(true)`; "does not crash" tests assert a state or an emitted request instead.
- [ ] The well-known sample credentials in `channel_tg_test.cpp:10-11` are replaced by obviously fake values.
- [ ] `min_coverage` in both workflows is raised to within 5 points of the measured value after the cleanup.
