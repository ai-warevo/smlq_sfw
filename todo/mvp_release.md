# MVP Release

## Goal

Ship the complete character as one stable production deployment: every feature phase delivered, one process, one configuration, one image — with the operation of it (health, backups, shutdown, runbook) as the release's own work, not as another feature.

## Scope

- The integration of all feature phases into one working system.
- Production hardening: readiness, graceful drain, backups, integrity checks, SLO dashboards, runbook.
- The release build and the deployment pipeline.

No new feature lands here. A capability that is not delivered by a feature phase ([the ladder](../docs/ROADMAP.md#planned-phases)) is not part of the release.

## Modules

### Integration

- Telegram Channel: auth, event loop, filter, presence, media, tools, management and moderation.
- Tools: the registry, the argument validation, the local and MCP providers, and the executor with its timeout and
  fail-open policy.
- Brain: prompt builder, memory, recall, facts, mood, personality, initiative, tool loop and live replies.
- External services: llama.cpp reply server, the embedding server, ComfyUI, Piper, transcription and vision, web ingestion.
- `aw::tobus` event bus, the shared events, and `aw::tpl` async runtime.

### Infrastructure

- `docker/compose.yml`, the local and prod overlays and the CPU/GPU profiles as they stand ([DOCKER](../docs/DOCKER.md)).
- `llama-server` CPU/GPU profiles, the embedding server, ComfyUI, Piper, and the persistent `data/`, `db_data/`, `models` and `ComfyUI-Shared` volumes.
- The infrastructure modules: `infra/telemetry`, `infra/http` (the shared transport and worker), `infra/llm` (the model server), `infra/speech`, `infra/comfy`, `infra/web`, `infra/character_spec`, `infra/mcp`, `infra/storage`.
- Readiness and liveness, structured logs, Prometheus metrics, graceful signal drain, backup rotation, migrations and the operator runbook.

### Release

- The release CI builds the pinned base image and the Release binary, runs format/tidy/tests/smoke, reports dependency and model hashes, and publishes only through a reviewed deployment action.
- The operator runbook covers QR re-authentication, model replacement, backup restore, database migration, ComfyUI/TTS/transcription failures, disk pressure and rate-limit incidents.

## Observability

- Retain every phase's trace, error-code, log, health and metric requirements.
- Release SLO dashboards cover uptime, message end-to-end latency, per-service availability/error/timeout, bus handler failures, active chats, queue depth, proactive suppression, memory search, TTS cache, storage size and backup age.
- Every cross-module and external-service record preserves the 16-character trace id. Metrics use bounded labels and never chat or user ids.
- Readiness fails when TDLib is unauthenticated, the database migration is incomplete, or the selected model server is unavailable; liveness stays independent of a transient external-service failure.

## Technical Decisions

1. Keep all contexts in one process and `InProcessBus` until the measured scaling trigger (70 % CPU or 80 % memory for 15 minutes, or a required independent restart/deployment) is met.
2. Use Compose health checks and dependency conditions; service start order alone is not readiness. CPU and GPU profiles are mutually exclusive.
3. SQLite WAL with daily/weekly backup rotation (7 daily, 4 weekly), integrity checks and migration versioning; PostgreSQL/pgvector remains an explicit later ADR.
4. Graceful shutdown: stop accepting new proactive work, cancel deadlines through `CancellationTokenSource`, stop TDLib input, `co_await bus.drain()`, flush metrics and logs, exit after bounded cleanup.
5. Production retries and circuit breaking stay at the external-service adapters that own them; Telegram flood waits use the server's delay; destructive management remains confirmation-gated.
6. Event structures and `core` interfaces do not change for a later bus transport: network serialization adds `aw::tobus::EventTraits` names and codecs plus transport configuration.

## Target Modules & Interfaces

- **Application**: release composition root, signal/shutdown coordinator, readiness/liveness, configuration validator.
- **Transport**: `IEventBus` with `aw::tobus::InProcessBus`, `EventBusConfig`, `EventBusFactory`, retained subscriptions.
- **Channel**: the complete `IChannel`, `IChannelQueries` and `IChannelManagement` implementation, with `IAuditStore` for its audit and confirmations.
- **Brain**: the orchestrator over `ILLMClient`, `IMemoryStore`, the prompt builder, the character engines (mood, personality, proactive) and the tools domain injected as `core::IToolExecutor`.
- **External services**: `IImageGenerator`, `ITTSClient`, `IWebContentSource`, `ITranscriber`, `IImageDescriber`.
- **Persistence**: every table in the one `state.sqlite3`, its numbered migrations, backup/restore and the integrity check.
- **Tests**: end-to-end fake-service pipeline, restart/session persistence, migration and backup restore, readiness transitions, graceful drain, rate limits, release smoke.

## Success Criteria

- [ ] All modules work together in the single-process architecture.
- [ ] The bot replies, generates photos, sends voice, hears and sees, searches memory, discusses configured content and takes initiative within its limits.
- [ ] Management operations are confirmation-gated, idempotent and auditable.
- [ ] Compose orchestration works for dev and prod; CPU/GPU profiles are mutually exclusive.
- [ ] Health, readiness, graceful shutdown, backups, metrics, logs and runbooks support 24/7 operation.
- [ ] Release CI's format, lint, Debug/Release builds, tests and image smoke checks pass.
- [ ] No unresolved architecture question blocks the release review.
