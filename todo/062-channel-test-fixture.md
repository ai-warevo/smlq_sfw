# 062 — Extract the shared channel test fixture

## Context

`lib/domains/channel_tg/tests/test_tg_channel.cpp` is 2,452 lines and 79 Catch2 cases. Its first 440 lines are support code shared by every case: the constants (`kSelf`, `kHusband`, `kFriend`, `kChat`, `kServerTime`, `kLimit`), `RecordingTelemetry`, the `td_api` builders (`make_user`, `text_of`, `reply_of`, `code_points`, the UTF-8 samples) and the `Fixture` that starts a real channel around `testing::FakeTdClient` and drives it through its receive loop.

Splitting the file by behaviour (063–066) needs that support in one place every new test file includes. Doing it first, as a pure move, keeps the later splits diffs of moved `TEST_CASE` blocks only.

## Scope

Move the support block into `lib/domains/channel_tg/tests/channel_fixture.hpp` (test support stays under `tests/`, never under `include/`). Keep the helpers that one group of cases uses (`BlockingProvider`, `StartGate`, `spend_a_window`) in the monolith for now; the split task of their group moves them. No case is edited, reordered or renamed.

## Acceptance Criteria

- [ ] `tests/channel_fixture.hpp` holds the constants, `RecordingTelemetry`, the `td_api` builders and the `Fixture`, with a hand-written include guard in the existing `tests/` form and a comment at the top saying what the header is for.
- [ ] `test_tg_channel.cpp` includes it and contains only the cases and their group-local helpers.
- [ ] `ctest --preset clang-22-libcxx-debug -N` lists the same 178 tests with the same names as before the change (captured to a file and compared).
- [ ] No case changed: `git diff --stat` shows the monolith losing roughly the moved lines and the new header gaining them; no assertion, tag or case name is touched.
- [ ] `make quick DOMAIN=channel_tg PRESET=clang-22-libcxx-debug` passes.
- [ ] `make gate PRESET=clang-22-libcxx-debug` passes.

## Dependencies

- After 061 (the series' base).

## Deliverable

`tests/channel_fixture.hpp` and a monolith reduced to cases; the test count is the proof that nothing was lost.
