# 035 — Health state and metrics required by Alpha 1 do not exist

- **Priority:** Medium
- **Category:** Observability / Scope gap

## Affected files & line numbers

- `lib/telemetry/` — contains only `logger.hpp` / `logger.cpp`; `AGENTS.md:11` describes the module as "logging (spdlog), metrics, tracing".
- `docs/mvp_alpha1.md:55-56,87` — health (uptime, last message time, readiness/auth state) and Prometheus counters/histogram are Alpha 1 success criteria.
- `docs/ARCHITECTURE.md:127-130` — lists the metric names.
- `README.md:80`, `.env.example:25`, `compose.yml:15` — `METRICS_BIND` is documented; no code reads it.
- `compose.dev.yml:24-25` — publishes port 9090, on which nothing listens.
- `lib/core/include/core/config.hpp:55-56` — `telemetry_enabled`, `metrics_bind` unused.
- `compose.yml:25-43`, `docker/Dockerfile.prod` — no health check for the application container.

## Problem

There is no way to ask a running process whether it is authorised, when it last handled a message, or how many sends failed. Combined with task 008 a dead channel is invisible from outside.

## Risk

Outages are detected by the user noticing silence. Compose and orchestrators cannot gate or restart on health.

## Acceptance Criteria

- [x] A health state object in `telemetry` records start time, auth state, last received and last sent timestamps; domains update it through an interface defined in `core`.
- [x] The state is exposed in a way a container health check can use (HTTP endpoint on `METRICS_BIND`, or a status file / CLI probe — one mechanism, documented).
- [x] Counters `tg_messages_received_total{status}`, `tg_messages_sent_total{status}` and histogram `tg_message_processing_seconds` exist with bounded labels and no chat or user ids.
- [x] `compose.yml` and `Dockerfile.prod` define a health check that fails when the channel is not authorised or has terminated.
- [x] Until this is implemented, `METRICS_BIND`, the published port, and the "(future)" wording are consistent across README, Compose, and ARCHITECTURE.md.
