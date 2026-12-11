# 096l — e2e: configuration and reload (11 cases)

**Status: planned.**

## Why

Eleven process cases pin which file is read, what validation refuses and what a reload applies. They drive the real
`app::run` and, for the reload cases, the real `ConfigReloader` over a file the runner edits.

## Acceptance Criteria

1. `scripts/e2e/process/configuration.py` implements `E2E-CONFIG-01..11`, asserting the exit codes, the `Critical`
   lines, the `config_reload` records, the prompt source swap and the restart-only naming as the catalog states.
2. The sandbox writes each `cfg/*.json` over a merged base, uses the fake credentials and temp paths, and starts the
   test-mode binary where the case needs a running graph; command/exit-only cases use the installed binary.
3. `make e2e --only E2E-CONFIG-` runs 11 and reports 0 missing; coverage shows the domain complete.
4. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
5. One commit: `test(e2e): cover configuration and reload`, deleting this task file.

## Files

1. `scripts/e2e/process/configuration.py`; `scripts/e2e/support.py` config/reload helpers.
2. `docs/e2e/configuration.md` only if a case is found wrong.

## Dependencies

- After 096d.

## Out of scope

- A container's configuration — the Compose cases stay manual-live.
