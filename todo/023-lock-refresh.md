# 023 — The Conan lock refreshes itself: a weekly PR when ConanCenter moves

**Status: decided, not implemented.**

## Why

`conan/conan.lock` pins every ConanCenter recipe, and `make ci-lock-check` fails a pull request whose
`conanfile.py` disagrees with the lock — so the lock can never silently drift from the *manifest*. What nothing
does is notice that the lock is **behind ConanCenter**: `openssl/3.6.5` against a locked `3.3.2` is the example
`DEVELOPMENT.md § Conan and lockfiles` gives for a difference CI deliberately ignores. Security fixes in
`openssl`, `libcurl`, `zlib` — three dependencies the release image links — arrive only when someone remembers
to run `make local-lock` by hand.

`make local-lock` already does the refresh correctly (`--update`, unlocked resolve, first-party recipes
excluded). What is missing is a clock and a pull request.

## Acceptance Criteria

1. `.github/workflows/on_schedule__lock_refresh.yml`: `schedule: cron: '0 6 * * 1'` (Monday 06:00 UTC) and
   `workflow_dispatch` (so the first run is manual and observable). Permissions `contents: write`,
   `pull-requests: write` — scoped to this workflow's job, as `on_wfd__release.yml` scopes `packages: write`.
   `timeout-minutes: 30`. Concurrency group `lock-refresh`, `cancel-in-progress: true`.
2. The job, in the project's CI image (`ghcr.io/ai-warevo/smlq_sfw/ci-cpp23:<variant>`, the same
   `docker_image_prefix` every other workflow passes): `make deps PRESET=gcc-15-debug` → `make local-lock
   PRESET=gcc-15-debug` → `git diff --quiet conan/conan.lock && exit 0` (nothing moved: green, no PR) →
   otherwise `make test PRESET=gcc-15-debug` **on the refreshed lock** (a lock that resolves but does not
   build or pass is a rollback candidate, not a PR) → `make ci-lock-check` → open or update one PR, title
   `chore(deps): conan.lock — ConanCenter moved`, body = the `git diff conan/conan.lock` of recipe
   `name/version` lines (`scripts/lock.py`'s `names(path)` already extracts exactly those from a lockfile — the
   same list `check` compares), labelled `ci, deps`. A failing test stops the job and the PR is **not** opened;
   the failure is the signal, not a PR to review.
3. The PR is one per week at most: an existing open PR with that title is updated (force-push to its branch),
   never a second one.
4. `docs/DEVELOPMENT.md § Conan and lockfiles` gains one sentence after the `ci-lock-check` paragraph: the lock
   is refreshed by the Monday job, as a PR that has already built and tested against the new lock; `make
   local-lock` remains the way to take a release early. `docs/ARCHITECTURE.md § Build and Test`, the ConanCenter
   row of the pinning table, gains the same clause so the two documents do not disagree.
5. The `schedule` trigger fires only on the default branch — the task records in its commit body that the
   workflow is on `main` (a scheduled workflow on a branch does not run) and that the first manual
   `workflow_dispatch` run produced: no diff, or a PR that passed CI.
6. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.

## Files

1. `.github/workflows/on_schedule__lock_refresh.yml` (new).
2. `docs/DEVELOPMENT.md`, `docs/ARCHITECTURE.md` — one sentence each.
3. One commit: `ci(deps): the Conan lock refreshes itself — a Monday PR that has already built and tested`,
   deleting this task file.

## Out of scope

Auto-merge of the PR (a human reads a dependency diff); Dependabot for Actions (task 022); the TDLib recipe
pinned by hash (a TDLib bump is a source change, never a lock refresh).
