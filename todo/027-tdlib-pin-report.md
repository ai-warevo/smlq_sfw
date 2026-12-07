# 027 — TDLib 1.8.71: know how far behind upstream the pin is

**Status: decided, not implemented.**

## Why

TDLib is pinned by the commit and `sha256` in `conan/recipes/tdlib/conanfile.py` (`version = "1.8.71"`), fetched
as one archive — the right pin for a library whose API moves between releases (`ARCHITECTURE.md § Build and
Test`, the pinning table). What nothing does is tell anyone that a newer TDLib exists. `mvp_rc2.md` and
`mvp_rc1.md` both say "exact generated names are verified against the pinned headers at implementation time"
— so a stale pin is a silent drift in every plan's assumptions, and TDLib fixes (login flows, proxy handling,
flood-wait behaviour — all three are this bot's daily path) arrive only when someone looks.

A bump is **never** automatic here: a new TDLib is a source change that can break `channel_tg`. The task
delivers the *signal*, not the change — the same division as 023 (lock refresh builds and tests; a human
merges).

## Acceptance Criteria

1. `scripts/tdlib_pin.py` (standard library only): reads `version` and the pinned commit from
   `conan/recipes/tdlib/conanfile.py`; fetches `https://api.github.com/repos/tdlib/td/tags?per_page=30` and
   `…/commits/<pinned>`; prints the pinned version, the pinned commit's date, the newest tag, and the number
   of commits between (`compare/<pinned>...<newest>` from the API — `ahead_by`). Exit 0 when the pinned tag is
   the newest, 0 with a `--stale-exit` flag honoured only when `ahead_by > 0` (the flag is what the workflow
   uses; the default is informational). Network failure → exit 2 with the message, never a silent 0.
2. `make tdlib-pin` in `mk/ci.mk` (CI-zone: read-only, needs network) prints the report; listed in `help` as
   `Show how far the TDLib pin is behind upstream`. **Not in `local-gate`** — the gate is offline.
3. `.github/workflows/on_schedule__tdlib_pin.yml`: `schedule` weekly (Monday, after 023's lock job so the two
   reports never collide in the issue tracker), `workflow_dispatch`, `timeout-minutes: 10`, `contents: read`.
   On `--stale-exit` non-zero it opens (or updates) **one** issue titled `TDLib <newest> is available — pinned
   <pinned> (<n> commits behind)`, body = the script's report plus the compare URL, labelled `deps`. The issue
   is **closed automatically** when the pin is current (the job searches for the open issue by title prefix and
   closes it) — so the issue's existence means exactly "behind", and nothing lingers after a bump.
4. The issue body names the bump procedure from `ARCHITECTURE.md § Build and Test`'s table in three lines:
   edit `version` + commit + `sha256` in the recipe, `make deps PRESET=gcc-15-debug` rebuilds TDLib (~40 min),
   `make local-gate` — and that `mvp_rc*.md`'s "verified against the pinned headers" clauses are re-checked at
   the bump, not at the plan's writing.
5. `docs/ARCHITECTURE.md § Build and Test`, the `tdlib` row of the pinning table, gains one sentence: a
   weekly job reports how far the pin is behind as an issue that closes itself on bump; the bump stays manual
   and is a source change.
6. The first `workflow_dispatch` run is observed and its output recorded in the commit body: either
   "1.8.71 is current" or the issue it opened (which stays open — that is correct).
7. `make tdlib-pin` prints a report (this needs network; on an offline host it prints the exit-2 message, which
   is also a pass for this criterion); `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.

## Files

1. `scripts/tdlib_pin.py` (new).
2. `mk/ci.mk`, `Makefile` — the target and its help line.
3. `.github/workflows/on_schedule__tdlib_pin.yml` (new).
4. `docs/ARCHITECTURE.md` — the table row.
5. One commit: `ci(deps): a weekly report on how far the TDLib pin is behind upstream`, deleting this task
   file.

## Out of scope

Bumping TDLib (a source change, its own task when the issue says so); pinning `../td` (foreign, read-only);
the Conan lock (023). A unit test for the script's parsing (the exit-code pattern of 025) is added **with**
025 if that lands first, or here if not — the `tags`/`compare` JSON is a fixture file, never a live call.
