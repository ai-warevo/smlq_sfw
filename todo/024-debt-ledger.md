# 024 — The `ponytail:` markers become a ledger the gate can read

**Status: decided, not implemented.**

## Why

Eight `ponytail:` comments mark a deliberate shortcut with its ceiling and upgrade path — the convention
`AGENTS.md` and `docs/CODING_CONVENTIONS.md § OS primitives` prescribe for "a Windows half never exercised on
the real OS" and for every deferred fix. Today they live only in the source: nothing lists them, nothing counts
them, and nothing notices when one is paid off (the marker left behind) or when a new shortcut is taken without
one (the debt that isn't even marked). The session that found the first three of them did so by grepping.

The repository already has the pattern for "a catalog that cannot drift from the code": `DOMAIN_RULES.md` is
generated from rows and `rules-check` fails the gate when they disagree. A debt ledger is the same shape, one
row per marker, and far smaller.

## Acceptance Criteria

1. Every `ponytail:` marker in `app/` and `lib/` is brought to one format — a block comment whose first line
   is `/* ponytail: <ceiling> — <upgrade path>`, one sentence each side of the em dash, no line over 120
   columns. The eight today (verified by grep) are rewritten to it without changing their meaning:
   `prompt_thread.cpp` (tty bytes out of reach), `tg_channel_factory.hpp` (a fixed value, not yet a
   `telegram.*` setting), `tg_channel_impl.hpp` (a third part inside the burst window is lost),
   `win32/console_line.cpp`, `win32/private_dir.cpp`, `win32/process.cpp`, `win32/terminal_echo.cpp` (the four
   never-exercised Windows halves), `qr/src/qr_code.cpp` (remainder bits left light).
2. `docs/DEBT.md` is **generated**: a table `| Marker | File:line | Ceiling | Upgrade path |`, one row per
   match of `^\s*/\* ponytail: (.+?) — (.+?) \*/?\s*$` across `app/` and `lib/`, sorted by path. The generator
   is `scripts/gen_debt.py` (Python 3 standard library, the `gen_domain_rules.py` shape): default rewrites the
   file, `--check` never writes and fails when the file on disk differs from what the markers generate —
   a debt paid without deleting its marker, a marker added without regenerating, a line moved.
3. `make debt-check` in `mk/ci.mk` beside `rules-check`, with its `# make debt-check` comment; listed in the
   root `Makefile`'s `help`; **in `local-gate`** right after `rules-check`. The gate's help line becomes
   `Commit gate: format, test, lint, rules-check, debt-check` — and if 016's `docs-check` has landed, both.
4. `scripts/tests/test_gen_debt.py` (the `test_lock.py` shape — a temp dir per case) pins three findings: a
   marker whose text does not match the format is reported by path with its line; a `DEBT.md` missing a row
   fails `--check`; a `DEBT.md` carrying a row for a marker that no longer exists fails `--check`.
   `make lint` runs it (`unittest discover`), so the gate covers the generator's own behaviour.
5. `docs/DEBT.md` opens with one paragraph: what a marker is for (a deliberate shortcut with a known ceiling —
   not a TODO, not a bug), that the table is generated and `debt-check` keeps it current, and that paying a
   debt means deleting the marker *and* the row in the same commit (the regeneration does the row). The table
   starts with the count: `8 markers`.
6. `README.md § Documentation` gains `[Debt](docs/DEBT.md) — every deliberate shortcut, its ceiling and
   upgrade path, generated from the markers`. `AGENTS.md § Comments` gains the router line
   **A `ponytail:` names the ceiling and the upgrade path** → `docs/CODING_CONVENTIONS.md § Comments`, which
   gains the full rule (the format of criterion 1 and "delete the marker when the debt is paid").
7. `make debt-check` → `docs/DEBT.md is current (8 markers)`; `make local-gate
   PRESET=clang-22-libcxx-debug` → `GATE PASSED`.

## Files

1. The eight source files — marker reformatting only (criterion 1).
2. `scripts/gen_debt.py`, `scripts/tests/test_gen_debt.py`, `docs/DEBT.md` (new, generated).
3. `mk/ci.mk`, `mk/local.mk`, `Makefile` — the target and the gate.
4. `README.md`, `AGENTS.md`, `docs/CODING_CONVENTIONS.md` — the rule.
5. Checks (criterion 7), then one commit: `feat(debt): the ponytail markers are a generated ledger the gate
   keeps current`, deleting this task file.

## Out of scope

Paying any of the eight debts (each is its own task when its phase comes — the four Windows halves need a
real Windows console, which CI does not have); a `// TODO` sweep (those are forbidden by § Comments already).
