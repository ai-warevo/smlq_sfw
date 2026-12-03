# 054 — The echo test waits for the real 1.5–3 s delay

- **Priority:** Low
- **Category:** Testing / Speed and flakiness

## Affected files & line numbers

- `lib/brain/src/orchestrator.cpp:68-73` — the delay range and random source are hard-coded inside `echo_task`.
- `lib/brain/tests/test_echo.cpp:25-33` — polling helper with a 6 s default timeout.
- `lib/brain/tests/test_echo.cpp:66-70` — the test blocks until the real delay elapses.
- `docs/mvp_alpha1.md:42,86` — delay requirements (1.5–3 s, plus a response-length component capped at 2 s that is not implemented).

## Problem

One unit test takes up to three seconds of wall time, and its 6 s limit leaves a factor of two before failure under TSan, coverage instrumentation, or a loaded CI runner. The delay bounds themselves — the documented requirement — are not asserted: a delay of 0 ms or 5 s would pass.

## Risk

Slow suite, sporadic CI failures, and an untested timing contract.

## Acceptance Criteria

- [ ] The delay policy (range, random source, optional length component) is a small injected object with the documented defaults.
- [ ] Unit tests use a zero-delay policy and finish in milliseconds.
- [ ] A separate test asserts the default policy returns values in `[1500, 3000]` ms over many samples.
- [ ] The response-length delay from `mvp_alpha1.md:42` is implemented in that policy or removed from the document.
