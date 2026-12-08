# 040 — repo: the leak surfaces a checkout can produce are ignored or fixed

**Status: decided, not implemented.**

## Why

`docker/compose.local.yml` bind-mounts `./db_data` (where Beta 1's memory database will live) and `./ComfyUI-Shared`, but neither is ignored, so one local Compose run materialises a root-owned directory in the checkout that `git add -A` would commit; `reference/` has the same gap. Separately, the WireMock double mounts `./tools/wiremock/__files` while the tracked directory is `__files__`, so the mapping's `bodyFileName` resolves to nothing and the integration profile answers 404 (a broken double, not a vulnerability). The live `.env` at the repository root is untracked and never committed (not in history), but it holds real credentials, and the local session in `data/` is unencrypted while `telegram.tdlib_db_key` is empty — both are operator actions.

## Acceptance Criteria

1. `.gitignore` gains `db_data/`, `ComfyUI-Shared/` and `reference/` (mirroring `.dockerignore`); `git status --ignored` shows them ignored.
2. The WireMock directory and the mount agree on `__files` (rename the tracked `__files__` and its references, or change the compose mount), and the `bodyFileName` path in the mappings exists under the mounted directory; the integration profile's LLM reply resolves.
3. `docs/LOCAL.md` (or CONFIGURATION) gains one line: `.env` is legacy and unused; a local session needs a `telegram.tdlib_db_key`, not the default.
4. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
5. One commit: `chore(repo): the leak surfaces a checkout can produce are ignored or fixed`, deleting this task file.

## Files

1. `.gitignore`.
2. `docker/compose.local-wiremock.yml`, `tools/wiremock/__files__` renamed to `tools/wiremock/__files` (or the mount changed), `tools/wiremock/mappings/**` only if a path is named there.
3. `docs/LOCAL.md` (or `docs/CONFIGURATION.md`).

## Out of scope

Deleting the local `.env` and rotating the api_hash (operator actions, not a commit); setting the operator's `tdlib_db_key`; the build, dist and test artifacts already ignored.
