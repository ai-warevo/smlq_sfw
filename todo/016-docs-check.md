# 016 — `docs-check`: the gate fails on a stale documentation index

**Status: decided, not implemented.**

## Why

`docs/DOMAIN_RULES.md` is the one page that cannot go stale: `rules-check` regenerates it from the rows and fails
the gate when the file on disk differs. Every other cross-reference in `docs/` is kept by hand and goes stale by
*addition* — a new page nobody links from `README.md`, a new `local-*` / `prod-*` / `ci-*` target no doc names, a
heading that is renamed under a link that pointed at its anchor. Nothing notices until a reader does.

The index facts are mechanical: which files exist, which targets exist, which anchors exist. A check can compare
them in about the time `rules-check` takes.

## Acceptance Criteria

1. `scripts/docs_check.py` (Python 3 standard library only, like `gen_domain_rules.py`) runs from the repo root and
   fails — naming file and line — on each of:
   - **an unindexed page:** a `docs/*.md` file that `README.md` does not link to (`](docs/<name>.md`);
     `ROADMAP.md` counts through its link, `DOMAIN_RULES.md` through its link);
   - **an undocumented target:** a Makefile target matching `^(local|prod|ci)-[a-z0-9-]+$` (read from the `target:`
     lines of `Makefile` and `mk/*.mk`, not from `make -n`) that no file under `docs/*.md` mentions as
     `` `make <target>` `` or `make <target>` (backtick or space after the name, so `local-docker-up` does not
     satisfy `local-docker-`);
   - **a broken reference:** a relative Markdown link `[..](path)` or `[..](path#anchor)` in `README.md`,
     `AGENTS.md`, `docs/*.md`, `todo/*.md` whose file does not exist, or whose `#anchor` is not the slug of a
     `#`-heading in that file (slug: lowercase, spaces → `-`, every other non-alphanumeric dropped — GitHub's rule).
     Absolute URLs and bare `#anchor` links inside one file are skipped;
   - **a stale check result:** the script's own output when run with `--check` is compared against nothing — it
   prints one line per finding and exits 1 when there is any, `docs-check: <n> files, <m> targets, every link
   resolves` and exits 0 otherwise.
2. `scripts/tests/test_docs_check.py` pins the three findings with a temporary directory per case (write a
   `README.md` + `docs/x.md` unlinked; a `mk/x.mk` with `local-thing:` undocumented; a `docs/x.md` linking
   `missing.md` and `DEVELOPMENT.md#no-such-heading`), asserting the exit code and that each message names the
   offending path. `make lint` already runs `python -m unittest discover -s scripts/tests`, so the gate covers
   them; the script itself is run by the new target in the gate (criterion 4).
3. `mk/ci.mk` gains `docs-check:` → `@$(PYTHON) scripts/docs_check.py`, with the `# make docs-check` comment above
   it in the file's style; `.PHONY` extended; the root `Makefile`'s `help` gains one line in the `rules-check`
   group (`Fail when a docs page is unindexed, a target undocumented or a link broken`).
4. `local-gate` (`mk/local.mk`) runs `docs-check` right after `rules-check`; its help line becomes
   `Commit gate: format, test, lint, rules-check, docs-check`. The check runs on every OS (pure text, no tools).
5. The tree passes the day it lands. It does not today: **three targets are documented nowhere** —
   `local-docker-logs` (`mk/local.mk`), `prod-config` and `prod-llm` (`mk/prod.mk`) — read each recipe's own
   comment and add it to the doc that owns its scenario (`docs/LOCAL.md`, `docs/DOCKER.md` /
   `docs/DEPLOYMENT.md`), as `` `make <target>` `` in the same commit. The check is not weakened for them and
   they are not added to a list of exceptions. The commit body carries the first green line
   (`docs-check: 12 files, 26 targets, every link resolves`).
6. Docs: `docs/DEVELOPMENT.md` names `docs-check` beside `rules-check` in the two sentences that list the gate's
   checks (§ Build loop) and the `scripts/` helpers paragraph; `AGENTS.md § Task loop` step 3 names it in the
   gate's list. `README.md § Documentation` unchanged (it is what the check reads).

## Files

1. `scripts/docs_check.py`, `scripts/tests/test_docs_check.py`.
2. `mk/ci.mk`, `mk/local.mk`, `Makefile`.
3. `docs/DEVELOPMENT.md`, `AGENTS.md`.
4. Checks: `make docs-check`, `make lint` (runs the new tests), `make local-gate PRESET=clang-22-libcxx-debug`
   → `GATE PASSED`. One commit: `feat(docs): docs-check — the gate fails on an unindexed page, an undocumented
   target or a broken link`, deleting this task file.

## Out of scope

Checking prose *claims* (task 018); generating the config table; checking `.github/*.md` links (the PR template
links `docs/ARCHITECTURE.md` relatively from `.github/` — add it to the file list when it first breaks).
