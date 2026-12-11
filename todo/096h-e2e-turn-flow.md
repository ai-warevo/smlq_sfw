# 096h — e2e: the lane and the two other turn producers (13 cases)

**Status: planned.**

## Why

The lane, coalesced bursts, the husband's priority, the proactive tick and the deferred queue are the heart of the
graph. `E2E-BRAIN-02` is the 096c smoke; this task closes the rest with the injected clocks and sleeper.

## Acceptance Criteria

1. `app/tests/e2e/turn_flow_test.cpp` implements `E2E-BRAIN-01` and `E2E-BRAIN-03..13`, each tagged
   `[e2e][E2E-BRAIN-XX]`, with the lane-order holds, the `brain_*` metrics, the deferred rows and the proactive
   suppression reasons as the catalog states.
2. The proactive engine and the deferred scheduler are started from the rig with the injected wall clock, calendar and
   sleeper; no case sleeps on a real interval.
3. `make e2e --only E2E-BRAIN-` runs 13 and reports 0 missing; coverage shows the domain complete and no extra ID.
4. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
5. One commit: `test(e2e): cover the turn flow`, deleting this task file.

## Files

1. `app/tests/e2e/turn_flow_test.cpp`; `graph_rig` extensions for the proactive/deferred producers.
2. `docs/e2e/turn-flow.md` only if a case is found wrong.

## Dependencies

- After 096c.

## Out of scope

- Memory writes and prompt content — task 096i.
