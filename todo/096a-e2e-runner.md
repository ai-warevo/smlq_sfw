# 096a — e2e: the runner, the coverage check and the make target

**Status: planned.**

## Why

The catalog in [E2E_SCENARIOS](../docs/E2E_SCENARIOS.md) is an executable specification but nothing runs it. This task
builds the on-demand entry point, the catalog parser and the coverage check that the twelve domain tasks fill in.

## Acceptance Criteria

1. `scripts/e2e_catalog.py` parses `docs/e2e/*.md` into `Case(id, kind, file, title, tag, drive, line)` and raises a
   clear error on a malformed case; `scripts/docs_check.py` reuses it, so the checker and the runner read one parser.
2. `scripts/e2e.py` supports `--list`, `--coverage`, `--only <prefix|ID>`, `--graph-only`, `--process-only`,
   `--strict`, `--preset`, `--verbose`. It reads the catalog, reports the 99 auto and 4 manual-live cases, and treats
   an unimplemented auto case as `MISSING` (a failure only under `--strict`, which is off until 096m).
3. `mk/e2e.mk` defines `make e2e E2E_ARGS='…'` and the Makefile includes it and lists it in `make help`; the target is
   **not** part of `make local-gate`.
4. The index's `db:` surface names `conversation_messages`, not the non-existent `messages` table.
5. `scripts/tests/` gains tests for the parser, the selection filters and the coverage arithmetic; they touch no
   network, Docker or process and run under `make lint`.
6. `make e2e --list` shows 103 cases and `make e2e --coverage` shows 0/99 implemented; `make local-gate
   PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
7. One commit: `feat(e2e): add the scenario runner and coverage check`, deleting this task file.

## Files

1. `scripts/e2e_catalog.py`, `scripts/e2e.py`, `scripts/tests/test_e2e.py`, `scripts/tests/test_e2e_catalog.py`.
2. `scripts/docs_check.py` (parser reuse), `docs/E2E_SCENARIOS.md` (the table name).
3. `mk/e2e.mk`, `Makefile`.

## Dependencies

- None. First task of the E2E block; 097 follows 096m.

## Out of scope

- Executing graph or process cases — tasks 096b and 096d.
- The strict default — task 096m.
