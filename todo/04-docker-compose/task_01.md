# Task 04: Docker and Compose Workflow

## Description

Implement the approved development and production container workflow around the existing Docker files and root layout. Optimize for fast C++ iteration: source and build directories are mounted, while the compiler, Conan dependencies, TDLib, and caches stay in reusable image layers/volumes.

## Context

Phase 0 requires `smlq`, `llama-server`, `comfyui`, and `tts`, persistent `data/` and `db_data/`, and mutually exclusive CPU/GPU LLM profiles. The existing repository already has `docker/Dockerfile.prod`, CI Dockerfiles, and `docker-compose.yml`; extend them instead of replacing them blindly.

## Read first

- `todo/03-tdlib/task_01.md`
- `docker/Dockerfile.prod`
- `docker/Dockerfile.ci.clang-22-libcxx`
- `docker/Dockerfile.ci.clang-22-libstdcxx`
- `docker-compose.yml`
- `.dockerignore`
- `.env.example`
- `docs/mvp_infra.md`, **Docker images and fast development**, **Compose services and profiles**, and **Configuration and secrets**
- `docs/PROJECT_CONTEXT.md`, **Data and runtime paths**

## Allowed to change

- `docker/**`
- `docker-compose.yml`
- `compose.yml`
- `compose.dev.yml`
- `compose.prod.yml`
- `.env.example`
- `.dockerignore`
- Docker-specific README/run instructions if needed

Do not change application C++, root CMake, Conan dependency wiring, or CI workflow files in this task.

## Execution checklist

- [x] Create or adapt a cacheable Clang 22/libc++ base stage containing compiler, CMake/Ninja, Conan, ccache, TDLib, and required runtime/build tools.
- [x] Keep production image free of source code, compiler, Conan cache, and build tools.
- [x] Create common Compose definitions for `smlq`, `llama-server`, `comfyui`, and `tts`.
- [x] Create dev override with mounts for source, `build/`, `data/`, `db_data/`, and compiler/package caches.
- [x] Create prod override with restart policy, resource limits, read-only image layer where compatible, and persistent data volumes.
- [x] Define mutually exclusive `cpu` and `gpu` LLM profiles; do not start both by default.
- [x] Add health checks and service readiness dependencies.
- [x] Keep Telegram credentials and model paths in environment/configuration, never in image layers.
- [x] Validate with `docker compose -f compose.yml config`, dev config, and prod config.
- [x] Build the affected image(s) if Docker is available and report unavailable Docker as an environment limitation.

## Acceptance criteria

- [x] Dev Compose supports incremental builds without rebuilding the image for source edits.
- [x] Prod Compose has all required services and persistent mounts.
- [x] CPU/GPU profiles are mutually exclusive and Compose files render successfully.
- [x] Existing production image behavior is preserved or the change is explicitly explained.
- [x] No application source or root CMake file was changed.

## Dependencies

- Depends on: Task 03.
- Blocks: Task 05.

## Deliverable

Dockerfiles/Compose files and validation output for dev and prod workflows.
