# MVP Release — Full Feature Set

## Goal

Deliver the complete AI character as one stable production deployment: Telegram interaction, local LLM replies, memory/search, initiative, emotion/personality, media generation, web analysis, and controlled user/group management.

## Scope

- All capabilities from previous phases working together.
- Additional Telegram features: mute, subscriptions, public search, profile and media operations.
- Stable 24/7 operation with health, metrics, backups, graceful shutdown, and runbooks.
- Docker Compose orchestration with CPU/GPU LLM profiles, ComfyUI, and TTS.

## Modules

### All Previous Modules

- Telegram Channel: auth, event loop, filters, presence, media, management, and moderation.
- Brain: LLM, memory, mood, proactive behavior, personality, prompt assembly, and decisions.
- External Services: llama.cpp, ComfyUI, TTS, and web clients.
- `aw::tobus` event bus, shared events/protocols, and `aw::tpl` async runtime.
- SQLite memory, historical ingestion, semantic router, search, observability, and configuration.

### Telegram Advanced

- Mute/unmute through `setChatMemberStatus` with restrict/administrator status objects.
- Profile through `setUsername`, `setBio`, and `setProfilePhoto`.
- Public discovery through `searchPublicChats` and message lookup through `searchChatMessages`.
- Channel subscriptions through `joinChat` and `leaveChat`.
- Full media upload/download and typed send commands.

### Infrastructure

- `docker/compose.yml`, `docker/compose.local.yml`, and `docker/compose.prod.yml` as they stand (the Infra phase is delivered; see [DEPLOYMENT.md](../docs/DEPLOYMENT.md)).
- `llama-server` CPU/GPU profiles, ComfyUI, Piper TTS sidecar, and persistent `data/`/`db_data/` volumes.
- Readiness/liveness, structured logs, Prometheus metrics, graceful signal drain, backup rotation, migrations, and operator runbook.

## Observability

- Retain all prior trace, error-code, log, health, and metric requirements.
- Release SLO dashboards cover uptime, message end-to-end latency, per-service availability/error/timeout, bus handler failures, active chats, queue depth, proactive suppression, memory search, TTS cache, storage size, and backup age.
- Every cross-module and external-service record preserves the 16-character trace id. Metrics use bounded labels and never use chat/user ids.
- Readiness fails when TDLib is unauthenticated, the database migration is incomplete, or the selected LLM service is unavailable; liveness remains independent of a transient external-service failure.

## Technical Decisions

1. Keep all contexts in one process and `InProcessBus` until the measured scaling trigger (70% CPU or 80% memory for 15 minutes, or a required independent restart/deployment) is met.
2. Use Compose health checks and dependency conditions; service start order alone is not readiness. CPU and GPU llama-server profiles are mutually exclusive.
3. Use SQLite WAL with daily/weekly backup rotation (7 daily, 4 weekly), integrity checks, and migration versioning. PostgreSQL/pgvector remains an explicit later ADR.
4. Apply graceful shutdown: stop accepting new proactive work, cancel deadlines through `CancellationTokenSource`, stop TDLib input, `co_await bus.drain()`, flush metrics/logs, and exit only after bounded cleanup.
5. Keep production retries and circuit breaking at external-service adapters. Telegram flood waits use server-provided delays; destructive management remains confirmation-gated.
6. Release CI builds the pinned base image and Release binary, runs format/tidy/tests/smoke checks, reports dependency/model hashes, and publishes only through a reviewed deployment action.
7. Maintain an operator runbook for QR re-authentication, model replacement, backup restore, database migration, ComfyUI/TTS failures, disk pressure, and rate-limit incidents.
8. Do not change event structures or core interfaces when a later bus transport is introduced; network serialization adds `aw::tobus::EventTraits` names/codecs and a transport-specific deployment configuration.

## Target Modules & Interfaces

- **Application**: release composition root, signal/shutdown coordinator, readiness/liveness server, and configuration validator.
- **Transport**: `IEventBus` facade with `aw::tobus::InProcessBus`, `EventBusConfig`, `EventBusFactory`, and retained `Subscription` handles.
- **Channel**: complete `IChannel` and `IChannelManagement` implementation with TDLib calls from earlier phases.
- **Brain**: orchestrator over `ILLMClient`, `IMemoryStore`, `IMoodEngine`, `IProactiveEngine`, and `IPersonalityEngine`.
- **External services**: `IImageGenerator`, `ITTSClient`, `IWebContentSource`, and common `IHttpClient`.
- **Persistence**: all memory/mood/management tables, schema migrations, backup/restore utility, and integrity check.
- **Observability**: `ILogger`, `IMetrics`, `IHealth`, Prometheus exporter, trace propagation, and audit sink.
- **Deployment**: Compose files, `config.json.example`, model/workflow mounts, health checks, resource limits, and CI artifacts.
- **Tests**: end-to-end fake-service pipeline, restart/session persistence, migration/backup restore, readiness transitions, graceful drain, rate limits, and Release smoke tests.

## Success Criteria

- [ ] All modules work together stably in the single-process architecture.
- [ ] Bot replies, generates photos, sends voice, searches memory, and discusses configured public content.
- [ ] Bot takes initiative within cooldown, budget, and quiet-hour limits and uses approved emotions/personality.
- [ ] Bot manages contacts, groups, channels, profile, media, and moderation with confirmation and audit controls.
- [ ] Docker Compose orchestration works in dev and prod; CPU/GPU profiles are mutually exclusive.
- [ ] Health/readiness, graceful shutdown, backups, metrics, logs, and runbooks support 24/7 operation.
- [ ] CI format, clang-tidy, Debug/Release builds, tests, and image smoke checks pass.
- [ ] All prior technical decisions are documented and no unresolved architecture question blocks the release review.
