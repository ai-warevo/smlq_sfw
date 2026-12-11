# 096m — e2e: the command line, exit codes and the full strict run (10 cases)

**Status: planned.**

## Why

The last block: the flags, the exit codes, import/approve/traces and the shutdown path, plus the switch that makes
`make e2e` strict and the whole 99-case catalog green.

## Acceptance Criteria

1. `app/tests/e2e/cli_graph_test.cpp` implements `E2E-CLI-06` (receive failures end the channel);
   `scripts/e2e/process/runtime_cli.py` implements `E2E-CLI-01..04` and `E2E-CLI-07..11`, using the installed binary
   for commands/exit codes and the test-mode binary for the one run that needs a reply and a signal.
2. `E2E-CLI-02` is re-scoped so it never mutates the developer's tree: it compares the built binary's `--version`
   with its start-up record; the dirty/clean build-info variants stay pinned by `app/tests/cli_test.cpp`.
   `E2E-CLI-05` and `E2E-CLI-12` (`[manual-live]`) stay an operator checklist.
3. `make e2e --strict` is the default; it runs 99 auto cases, reports 0 missing, lists the 4 manual-live cases and
   exits 0. `--list`, `--coverage`, `--only`, `--graph-only` and `--process-only` still work.
4. `docs/E2E_SCENARIOS.md` (the runner contract and drive wording), `docs/DEVELOPMENT.md` (the on-demand target),
   `docs/CONTRIBUTING.md` (when to run it) and `make help` describe the final suite; it is never part of
   `make local-gate`.
5. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`; the full `make e2e` run is reported with its
   counts.
6. One commit: `test(e2e): cover the command line and make the suite strict`, deleting this task file.

## Files

1. `app/tests/e2e/cli_graph_test.cpp`.
2. `scripts/e2e/process/runtime_cli.py`, `scripts/e2e.py` (strict default), `scripts/tests/test_e2e.py`.
3. `docs/E2E_SCENARIOS.md`, `docs/DEVELOPMENT.md`, `docs/CONTRIBUTING.md`, `Makefile`.

## Dependencies

- After 096b and 096d; the whole suite must be complete.

## Out of scope

- The live Compose entry points — `E2E-CLI-12` stays manual-live.
