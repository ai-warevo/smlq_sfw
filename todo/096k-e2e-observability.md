# 096k — e2e: health, metrics, logs and traces (10 cases)

**Status: planned.**

## Why

Ten process cases read `/health`, `/metrics`, the log sinks and the turn journal of the running test-mode binary.
`E2E-OBS-01` is the 096d smoke.

## Acceptance Criteria

1. `scripts/e2e/process/observability.py` implements `E2E-OBS-03..11` (with `E2E-OBS-01` from 096d), asserting the
   scraped families and label sets, the log rotation/absence rules, the metadata-only journal and the `--traces`
   output exactly as the catalog states.
2. `E2E-OBS-11` runs its own 500-turn setup rather than depending on the previous case's temp directory.
3. `E2E-OBS-02` (`[manual-live]`) is listed as manual and has no executable.
4. `make e2e --only E2E-OBS-` runs 10 auto cases and reports 0 missing; coverage shows the domain complete.
5. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
6. One commit: `test(e2e): cover observability`, deleting this task file.

## Files

1. `scripts/e2e/process/observability.py`; `scripts/e2e/support.py` helpers if a scrape/log assertion is shared.
2. `docs/e2e/observability.md` only if a case is found wrong.

## Dependencies

- After 096d.

## Out of scope

- The Compose health check on a real container — `E2E-OBS-02` stays manual-live.
