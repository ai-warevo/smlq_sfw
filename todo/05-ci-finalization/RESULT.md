# Task 05 — Result: Finalize CI

## Local command results

| Command | Result |
|---|---|
| `make lint` (clang-22-libcxx-debug) | Passed — build + clang-format check + clang-tidy, zero errors |
| `make build PRESET=clang-22-libcxx-debug` | Passed — configure, build, install to `dist/clang-22-libcxx-debug` |
| `make test PRESET=clang-22-libcxx-debug` | Passed — 3/3 tests (0.42 s) |
| `make coverage` (gcc-15-coverage) | Passed — 100% line/function/branch coverage on filtered sources (5 lines) |

Note: tdlib prebuilt binary for GCC 15 was missing from Conan cache; built locally with `--build=missing` on first coverage run. Subsequent runs succeed from cache.

## Unchanged gates (no changes needed)

- **`.clang-format` / `.clang-tidy`** — repository-root configs are sufficient; no duplicates created.
- **PR workflow** (`on_pr__main.yml`) — already calls lint, build, test, and coverage via shared reusable workflows. No changes.
- **Push build+coverage** (`on_push__main_build_n_coverage.yml`) — same reusable pattern with code signing enabled. No changes.
- **Release workflow** (`on_wfd__release.yml`) — shared version resolution, build matrix, sanitizers, Docker publish, and release publish all wired correctly.
- **Docker workflow** — matrix builds three variants (gcc-15, clang-22-libstdcxx, clang-22-libcxx) with GHA cache per variant. Verify job runs `conan list` in each image.

## Changes made

### 1. `.github/workflows/on_push__main_docker.yml` — added Compose path filter

```diff
     paths:
       - 'docker/**'
       - 'conan/**'
       - '.dockerignore'
+      - 'compose*.yml'
+      - '.env.example'
       - '.github/workflows/on_push__main_docker.yml'
```

**Why:** Task 04 created `compose.yml`, `compose.dev.yml`, `compose.prod.yml` at the repository root. The Docker workflow only triggered on `docker/**` and `.dockerignore`, so changes to Compose files were silently ignored. Adding `compose*.yml` and `.env.example` ensures CI rebuilds images when the container configuration changes.

### 2. `.github/workflows/on_wfd__release.yml` — pinned checkout action version

```diff
-      - uses: actions/checkout@main
+      - uses: actions/checkout@v4
```

**Why:** `@main` is a floating reference that can break on unexpected upstream changes. Pinned to `@v4` for reproducibility.

## Acceptance criteria

| Criterion | Status |
|---|---|
| Existing lint/build/test workflows still execute with current targets | ✅ Verified locally |
| Clang 22/libc++ is the documented primary CI path; no Clang 18 job added | ✅ No Clang 18 job exists |
| Docker changes are covered by the appropriate workflow path | ✅ Added `compose*.yml` + `.env.example` |
| No duplicate `.clang-format`/`.clang-tidy` configuration created | ✅ Single root-level configs |

## What was skipped (and when to add it)

- **Clang 18 job** — not required per mvp_infra.md; add if a dependency pins to it.
- **MSVC CI on Linux runners** — intentionally disabled (`enable_windows: false` in PR/push workflows); MSVC runs on Windows via release workflow only.
- **GHA cache tuning** — current `mode=max` per variant is sufficient for MVP; revisit if cache evictions cause build regressions.
