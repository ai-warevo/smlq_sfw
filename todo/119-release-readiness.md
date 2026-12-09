# 119 — app,telemetry: readiness is separate from liveness

**Status: decided, not implemented.**

## Why

[MVP Release](mvp_release.md) § Observability requires a readiness signal that is honest: the bot is not ready while
TDLib is unauthenticated, a migration is incomplete or the model server is unavailable, and a transient external
failure must not restart a healthy process. `/health` answers liveness today; this task adds the other question.

## Acceptance Criteria

1. A readiness endpoint (or an equivalent readiness body on the existing health server) answers 200 only when TDLib
   is authenticated and connected, every migration of this build ran, and the selected reply model server answered at
   least once since start; otherwise it answers 503 and names the failing condition in its body.
2. Liveness stays independent of every external service: a dead model server or a lost Telegram connection never
   fails it, and the existing container health check is reviewed so it checks the right one.
3. The readiness conditions are fed from the existing runtime state (`tg_health_authorized`/`tg_health_connected`,
   the graph's migration outcome, `llm_health_last_ok_timestamp_seconds`) — no new polling thread and no second
   source of truth.
4. The shutdown drain extends to the phases' own work: proactive work is refused first, manager deadlines are
   cancelled, then the documented order (stop accepting, stop Brain, drain, stop the channel) runs unchanged.
5. `app/tests/` pins each readiness transition (not authorized → 503, migration failed → 503, model never answered →
   503, all good → 200) and that liveness stays 200 through an external failure.
6. `docs/RUNTIME.md` § Health, `docs/DEPLOYMENT.md` and the compose health checks describe readiness versus liveness.
7. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
8. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
9. One commit: `feat(app,telemetry): readiness is separate from liveness`, deleting this task file.

## Files

1. `lib/infra/telemetry/src/metrics.cpp` (the readiness answer), `lib/core/include/core/telemetry/itelemetry.hpp` if a
   seam is needed.
2. `app/src/runtime.cpp`, `app/src/wiring/graph.{hpp,cpp}`, `app/tests/`.
3. `docker/compose.yml` (the health check), `docs/RUNTIME.md`, `docs/DEPLOYMENT.md`, `docs/DOCKER.md`.

## Dependencies

- After 118; every feature phase is in the tree.

## Out of scope

- A second process or a separate health service: one process, one endpoint.
- Automatic restarts on readiness failure: the operator's restart policy is the deployment's.
