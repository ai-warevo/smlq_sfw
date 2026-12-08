# 039 — ci: the write token is reachable only from a pinned workflow

**Status: decided, not implemented.**

## Why

Every reusable workflow and the `common__deploy_to_branch_io` action are referenced by `@main`, and some of those jobs hold `contents: write` while the deploy action is handed `GITHUB_TOKEN` as an input. `ai-warevo/.github` is shared by every project, so a push to its default branch runs in this repository on the next event. Third-party actions are already SHA-pinned; the first-party shared refs are the remaining mutable execution surface. Smaller issues: `packages: write` is granted workflow-wide although only the pushing job needs it; the TDLib-pin bot identifies its issue by a title prefix that any user can reproduce (it then closes or rewrites that issue); the lock-refresh PR body pastes package names into a Markdown fence; Conan is installed from PyPI unpinned; and the Dockerfile frontend tag is mutable.

## Acceptance Criteria

1. Every `uses: ai-warevo/.github/...@main` is pinned to a commit SHA (the tag in a comment), including the reusable workflows and the deploy action; the `.github/dependabot.yml` `github-actions` entry is confirmed to bump them (or a manual bump line is added to DEVELOPMENT), and the pinned SHA exists on `../.github` main.
2. `packages: write` moves from workflow level to the image-pushing job in `on_push__main_docker.yml`; the `verify` job keeps `contents: read`.
3. `on_schedule__tdlib_pin.yml` identifies the bot's issue by a maintainer-applied label (the existing `deps` label is enough) and never by the title prefix; a user-opened issue titled like the report without the label is left alone.
4. `on_schedule__lock_refresh.yml` escapes or neutralises backticks in the moved-recipe lines before they enter the PR body.
5. `docker/Dockerfile` pins `conan==2.35.0` (the version the repository builds with today), bumped deliberately like CMake and Doxygen, with a comment naming the bump rule.
6. The Dockerfile frontend reference is pinned by digest (`# syntax=docker/dockerfile:1.7@sha256:…`).
7. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`; `make ci-docker-check` and `make ci-lock-check` still pass (or the reasons are stated in the commit body).
8. One commit: `fix(ci): the write token is reachable only from a pinned workflow`, deleting this task file.

## Files

1. `.github/workflows/on_pr__main.yml`, `on_push__main_build.yml`, `on_push__main_coverage_n_pages.yml`, `on_wfd__release.yml`, `on_push__main_docker.yml`, `on_schedule__lock_refresh.yml`, `on_schedule__tdlib_pin.yml` (only the ones whose refs or permissions change).
2. `.github/dependabot.yml`, `docker/Dockerfile`, `docker/Dockerfile.prod` (the `# syntax` line).
3. `docs/DEVELOPMENT.md` or `docs/ARCHITECTURE.md` where the pinning table or its exception is stated.

## Out of scope

The CI image tags and the siblings' floating refs (documented owner decisions); the PR coverage job's `contents: write` (required by the called workflow's own job; narrowing it needs a change in the shared `../.github`, approved separately); Doxygen comment sanitisation (accepted: reviewed merges, single-owner origin).
