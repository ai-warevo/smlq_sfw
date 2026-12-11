# 096b — e2e: the in-process channel harness and the graph test binary

**Status: planned.**

## Why

The 60 `drive=graph` cases need the real channel and its filter over the fake `ITdClient`, with a temp DB, a profile
metrics registry and a captured log. This task adds that harness, the binary the runner invokes, and the first case.

## Acceptance Criteria

1. `app/tests/e2e/` gains `smlq_sfw_e2e_support` and `smlq_sfw_e2e_tests` targets: `BUILD_TESTING` only,
   `EXCLUDE_FROM_ALL`, **not** registered with `catch_discover_tests` and never installed, so `make test` and the gate
   do not run them.
2. The support library provides `E2eChannel` over `channel_tg::testing::make_test_channel` with `FakeTdClient`,
   `FakeClock`, `LogCapture`, a scratch SQLite file, the production `Telemetry` (`create("127.0.0.1:0")`, asserted
   through `render()`), and the catalog's ids `1000` (husband), `301` (contact), `900` (self).
3. `app/tests/e2e/channel_test.cpp` implements `E2E-CHAT-01` as `TEST_CASE(..., "[e2e][E2E-CHAT-01]")`; the runner runs
   it by tag, and `make e2e --only E2E-CHAT-01` passes.
4. The runner discovers graph tests through `--list-tests --reporter json`, executes selected IDs with
   `--reporter junit`, parses per-case results, and reports a selected ID with no test as a failure.
5. `mk/e2e.mk` builds `smlq_sfw_e2e_tests` before invoking the runner.
6. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`; one commit:
   `feat(e2e): add the in-process channel harness`, deleting this task file.

## Files

1. `app/tests/e2e/CMakeLists.txt` (or the block in `app/CMakeLists.txt`), `app/tests/e2e/harness.{hpp,cpp}`,
   `app/tests/e2e/channel_rig.{hpp,cpp}`, `app/tests/e2e/channel_test.cpp`.
2. `scripts/e2e.py` (graph execution), `mk/e2e.mk`.

## Dependencies

- After 096a.

## Out of scope

- The turn pipeline and the scripted model — task 096c.
- The process binary — task 096d.
