# 121 — release: the production pipeline and the operator runbook

**Status: decided, not implemented.**

## Why

The last phase ships the whole character: one process, one configuration, one image, with the operation of it — CI,
dashboards, health conditions and the runbook — as the release's own work. [MVP Release](mvp_release.md) § Modules and
§ Observability.

## Acceptance Criteria

1. The release CI builds the pinned base image and the Release binary, runs format/tidy/tests and `make smoke`,
   reports the dependency and model hashes, and publishes only through a reviewed deployment action. It uses the
   existing reusable-workflow inputs; a new input is added to the shared `.github` repository with the owner's
   approval before this workflow references it.
2. `docker/compose.yml` (with the local and prod overlays and the CPU/GPU profiles) is complete for the release:
   every service health-checked, `depends_on` declared only by the feature that calls it, CPU and GPU profiles
   mutually exclusive, and `make ci-docker-check` green for every rendered combination.
3. The SLO dashboards in `tools/grafana/` cover uptime, end-to-end message latency, per-service availability and
   errors, bus handler failures, active chats, queue depth, proactive suppression, memory search, the TTS cache,
   storage size and backup age — all derived from the existing metrics, with no new label carrying a chat or user id.
4. The operator runbook in [DEPLOYMENT](../docs/DEPLOYMENT.md) covers QR re-authentication, model replacement, backup
   restore, database migration, ComfyUI/TTS/transcription/web failures, disk pressure and rate-limit incidents, each
   with the exact command and the metric or log that says it happened.
5. [ROADMAP](../docs/ROADMAP.md) lists every delivered phase, the Delivered section names what the release includes,
   and no planned phase remains in the table.
6. A release dry run on this checkout passes: `make local-gate`, `make asan && make tsan`, `make coverage` where the
   toolchain has it, `make smoke`, and the Compose render check.
7. `make test PRESET=gcc-15-debug` passes (the build files move).
8. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
9. One commit: `feat(release): the production pipeline and the operator runbook`.
10. The same commit closes the phase: delete `todo/mvp_release.md` and move its row in [ROADMAP](../docs/ROADMAP.md)
    from Planned to Delivered with the one-line summary.

## Files

1. `.github/workflows/` (the release job), `CMakePresets.json`/`conan/` only if the Release build needs a value.
2. `docker/compose.yml`, `docker/compose.prod.yml`, `docker/profiles/`, `scripts/compose.py`,
   `scripts/check_docker.py` as needed.
3. `tools/grafana/` (the dashboards), `scripts/` (a hash report) and their tests.
4. `docs/DEPLOYMENT.md`, `docs/DOCKER.md`, `docs/ROADMAP.md`, `todo/mvp_release.md` (deleted).

## Dependencies

- After 120; every feature phase and the readiness/backup work are in the tree.

## Out of scope

- Anything that is not delivered by a feature phase: the roadmap's "beyond the plans" list stays out.
- Splitting the process across hosts: the scaling trigger in [ROADMAP](../docs/ROADMAP.md) has not been met.
