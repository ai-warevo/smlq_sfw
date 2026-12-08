# 022 — CI hygiene: job timeouts, Dependabot for the pinned Actions

**Status: decided, not implemented.**

## Why

**No direct job in the build, PR, docker or release workflows has `timeout-minutes`** (grep: 0 in each; the site
workflow's `changes` and `pages` jobs are the only two that do). The reusable workflows
bound their own jobs (15 / 90 / 60 minutes), so a hung compile dies there — but the jobs this repository *writes*
(`compose`, `verify`, `docker`, `resolve_version`, and any step before or after a `uses:`) run under the
runner's default of **360 minutes**. A wedged `docker build` or a `conan` install waiting on a network mount is
six paid hours and a red X that tells the next reader nothing.

**Five third-party Actions are pinned by commit SHA with the release named in a trailing comment** — the rule
`ARCHITECTURE.md § Build and Test` prescribes and documents the bump as a manual ceremony: resolve the tag,
edit every workflow, keep the comment honest. Dependabot does exactly that ceremony, on a schedule, as a PR the
existing CI verifies. It cannot manage Conan (no ecosystem support) — that is task 023 — but `github-actions` is
the one it was built for.

## Acceptance Criteria

1. Every job in `on_pr__main.yml`, `on_push__main_build.yml`, `on_push__main_coverage_n_pages.yml`,
   `on_push__main_docker.yml` and `on_wfd__release.yml` that has `runs-on:` directly (not through a reusable) gets
   `timeout-minutes:` beside it: `compose` 30, `verify` 30, `docker` 60, `resolve_version` 15 — each value is at
   least 3× the job's observed runtime on the last `main` run (read it from the Actions tab and record it in the
   commit body). Jobs that `uses:` a reusable get no timeout of their own — the reusable's bounds apply and a
   second one would hide which bound tripped. The site workflow's `changes` (5) and `pages` (15) already carry
   theirs.
2. `.github/dependabot.yml`: `package-ecosystem: github-actions`, `directory: /`, `schedule.interval: weekly`
   (monday), `open-pull-requests-limit: 5`, `commit-message: prefix: chore, scope: deps`, `labels: [ci, deps]`.
   The two labels exist (the task creates them if missing) — a label Dependabot cannot apply fails the run.
3. `ARCHITECTURE.md § Build and Test`, the GitHub Actions row of the pinning table, gains one sentence: the bump
   is Dependabot's weekly PR, which CI verifies like any other; the manual `git ls-remote` form remains for a
   release that must be taken early. The comment-after-SHA rule is unchanged — Dependabot writes the same
   `# vX.Y.Z` comment.
4. The first Dependabot run is checked: either it opens no PR (everything current) or it opens PRs that pass
   `on_pr__main`. The commit body states which.
5. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED` (the gate reads no workflow; the change is
   verified by the next CI run on `main`, which the task waits for before closing).

## Files

1. The five workflows under `.github/workflows/`.
2. `.github/dependabot.yml` (new).
3. `docs/ARCHITECTURE.md` — the table row.
4. One commit: `ci: job timeouts, and Dependabot keeps the pinned Actions current`, deleting this task file.

## Out of scope

Conan lock refresh (task 023); Dependabot for Docker base images (the `ubuntu:26.04` digest pin is bumped by
hand with the Dockerfile comment; the image is rebuilt per push anyway); a `renovate.json` — Dependabot covers
the one ecosystem present.
