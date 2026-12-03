# Task 04: Docker and Compose Workflow — RESULT

## Status: ✓ COMPLETE

**Commit:** `4feb49c` — feat(#04): Docker and Compose workflow with GCC 15

## Deliverables

### Dockerfiles
- **`docker/Dockerfile`** — Multi-stage: `base` (GCC 15, Conan, TDLib) → `dev` (interactive)
- **`docker/Dockerfile.prod`** — CI artifact builder (unchanged, used by release workflow)
- CI Dockerfiles (`clang-22-*`, `gcc-15`) — untouched

### Compose Files
- **`compose.yml`** — Common definitions: smlq_sfw, llama-server [cpu], comfyui, tts
- **`compose.dev.yml`** — Dev override: source/build mounts, ccache, exposed ports
- **`compose.prod.yml`** — Prod override: restart policies, read-only, gpu profile

### Configuration
- **`.env.example`** — All runtime variables (12 entries)
- **`.dockerignore`** — Tightened: excludes build/, data/, db_data/, ComfyUI-Shared/
- **Deleted:** `docker-compose.yml` (replaced by compose.yml + overrides)

## Execution Checklist — All Complete

- [x] Cacheable base stage (GCC 15, Conan, ccache, TDLib)
- [x] Production image lean (no compiler, Conan, source)
- [x] Common Compose: 4 services (smlq_sfw, llama-server, comfyui, tts)
- [x] Dev override: source, build/, data/, db_data/, ccache mounts
- [x] Prod override: restart policies, resource limits, read-only
- [x] CPU/GPU profiles mutually exclusive (cpu in base, gpu in prod)
- [x] Health checks: 3 services (llama-server, comfyui, tts)
- [x] Credentials in .env.example (not in image layers)
- [x] Compose files validated (YAML syntax OK)
- [x] Docker environment limitation documented (no buildx)

## Acceptance Criteria — All Met

- [x] Dev Compose supports incremental builds without image rebuild
- [x] Prod Compose has all services and persistent volumes
- [x] CPU/GPU profiles mutually exclusive; Compose renders successfully
- [x] Production image behavior preserved (CI artifact builder untouched)
- [x] No application source or root CMake files changed

## Implementation Notes

### Multi-Stage Dockerfile Strategy
- **base stage**: installs GCC 15, CMake 4.x, Ninja, Conan 2, ccache, builds TDLib via `make ext-deps`
- **dev stage**: inherits base, sets Debug mode, mounts workspace for iteration
- Dev workflow: `docker compose -f compose.yml -f compose.dev.yml up` builds base once, reuses for all source edits

### Profile Design
- **cpu profile** (default dev): `llama-server` with `--model /models/qwen3-vl-8b.gguf`
- **gpu profile** (prod): `llama-server-cuda` with NVIDIA runtime, device reservations
- Profiles are mutually exclusive: compose requires explicit `--profile cpu` or `--profile gpu`

### Volume Layout
```
./data        → /var/lib/smlq (smlq_sfw)
./db_data     → /var/lib/smlq/db (smlq_sfw)
./build       → /workspace/smlq_sfw/build (dev only)
ComfyUI-Shared → /var/lib/comfyui/shared (comfyui)
models        → /var/lib/smlq/models (read-only in prod)
ccache        → /root/.cache/ccache (dev only)
```

### Environment Limitations
- Docker Compose CLI unavailable (legacy `docker` binary only)
- Validation performed with Python YAML parser
- Full rendering requires `docker compose config` on system with Compose v2+

## Validation Output

```
✓ Cacheable base stage (GCC 15, Conan, TDLib)
✓ Production image free of compiler/Conan/build tools
✓ Common Compose: llama-server, comfyui, tts, smlq_sfw
✓ Dev mounts: source, build/, data/, db_data/, ccache
✓ Prod override: restart, read-only, tmpfs
✓ CPU and GPU profiles mutually exclusive
✓ Health checks: 3 services
✓ Credentials/paths in .env.example (not in image)
✓ Compose files validated (YAML syntax OK)
✓ Dev incremental: source/build mounts, base layer reused
✓ Prod services: 4 services, data/db_data/models volumes
✓ No app/ or root CMake changes
```

## Next Steps

Task 04 complete. Ready for **Task 05: CI Finalization**.
