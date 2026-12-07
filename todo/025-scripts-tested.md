# 025 — The gate's blind spot under `scripts/`: every helper's exit code is asserted

**Status: decided, not implemented.**

## Why

`AGENTS.md § Task loop` names it itself: *"the gate lints nothing else under `scripts/`, so a broken script can
sit under a green gate."* Eight helpers drive the Makefile; two have unit tests (`test_lock.py`,
`test_compose.py`). The other six are exercised only by being *run* — and four of them (`deps.py`,
`coverage.py`, `smoke.py`, `siblings.py`) are not even run by the gate, only by the targets that call them.
`gen_domain_rules.py` and `lint.py` run in the gate but nothing asserts what they do on failure.

The class of bug this lets through is specific and has happened in this repository's lifetime: a script that
exits 0 when its step failed. `lint.py`'s own header says it — "a skip that reads as success is how an unlinted
change reaches CI". Each helper is a few dozen lines of `subprocess` + `sys.exit`; the test is one case per
exit path.

## Acceptance Criteria

1. Read each of the six untested helpers and list its **exit paths** in the commit body — every `return` in
   `main()` and every `sys.exit`. This list is the test plan; a path that cannot fail is still listed and marked
   "cannot fail: <why>". The six: `deps.py`, `coverage.py`, `smoke.py`, `siblings.py`, `gen_domain_rules.py`,
   `lint.py`.
2. One test module per helper under `scripts/tests/` (`test_deps.py`, `test_coverage.py`, `test_smoke.py`,
   `test_siblings.py`, `test_gen_domain_rules.py`, `test_lint.py`), each in the `test_lock.py` shape: a temp
   directory per case, the helper imported as a module, `subprocess.run` replaced through the module's own
   seam (the `run()` function each helper already has, or `argparse`'s `--make=` if that is the seam) by a
   recorder that returns a scripted exit code and captures the argv. **No real tool is spawned and no real
   repository path is read** — the tests run on any OS in under a second.
3. For every exit path of criterion 1, one case asserts the helper's exit code **and** the argv it built: the
   success path returns 0 and ran the expected command; each failure path returns non-zero and did not run the
   next step; `lint.py` with `--skip-if-missing` returns the skip code when the tool is missing and the
   *failure* code when the tool is present and clang-tidy fails — the distinction the header calls the whole
   point. `gen_domain_rules.py --check` returns 1 and writes nothing when the doc is stale.
4. The script-side seam the tests need is added only where a helper has none, and it is the smallest one:
   a module-level `run(cmd) -> int` that `main()` calls. **Verified by grep:** `deps.py`, `coverage.py` and
   `lint.py` already have `run()`; `smoke.py`, `siblings.py` and `gen_domain_rules.py` do **not** — they call
   `subprocess` (2, 4 and 0 times respectively) or read the tree directly. Each of the three gets the one
   `run(cmd) -> int` (or, for `gen_domain_rules.py`, a `read(path) -> str` seam) that lets the test script the
   environment without touching it. No new flag, no `--dry-run`, no test-only module.
5. `make lint` runs them (`unittest discover -s scripts/tests` is already its first step), so the gate now
   fails on a helper whose exit code lies. `AGENTS.md § Task loop` step 4's sentence "the gate lints nothing
   else under `scripts/`, so a broken script can sit under a green gate" is **deleted** — it is no longer
   true — and the row's remaining text stands (`every target that calls the script changed … and its unit
   tests under scripts/tests/`).
6. `docs/DEVELOPMENT.md`'s `scripts/` paragraph gains one sentence: every helper's exit paths are pinned by a
   test under `scripts/tests/`, run by `make lint`.
7. `make lint` → all `scripts/tests` pass; `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.

## Files

1. The six helpers under `scripts/` — only where a seam is needed (criterion 4); no behaviour change.
2. `scripts/tests/test_{deps,coverage,smoke,siblings,gen_domain_rules,lint}.py` (new).
3. `AGENTS.md`, `docs/DEVELOPMENT.md` — the two sentences.
4. One commit: `test(scripts): every helper's exit code and argv is asserted — a broken script no longer sits
   under a green gate`, deleting this task file.

## Out of scope

Refactoring the helpers (a seam only); `ci-docker-check` (its subject is `compose.py`, which has tests);
the Makefile recipes themselves (a recipe that calls a tested helper with the wrong arguments is lint's
`--make` check's territory).
