# 096g — e2e: rate (10 cases)

**Status: planned.**

## Why

The four token buckets, the flood pause and the cost of a refusal are all `drive=graph`; the fake steady clock makes
them deterministic.

## Acceptance Criteria

1. `app/tests/e2e/rate_test.cpp` implements `E2E-RATE-01..10`, each tagged `[e2e][E2E-RATE-XX]`, advancing the injected
   `FakeClock` exactly as each case's Setup says and asserting the drop line, the `tg_messages_received_total` delta,
   `tg_messages_sent_total` and the limiter metrics.
2. `make e2e --only E2E-RATE-` runs 10 and reports 0 missing; coverage shows the domain complete and no extra ID.
3. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
4. One commit: `test(e2e): cover rate`, deleting this task file.

## Files

1. `app/tests/e2e/rate_test.cpp`; channel-rig helpers only if needed.
2. `docs/e2e/rate.md` only if a case is found wrong.

## Dependencies

- After 096b and 096c.

## Out of scope

- Telegram's own flood-wait state as the user sees it — the catalog's note keeps that a future manual-live case.
