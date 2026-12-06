# smlq_sfw Project Context

The product decisions the MVP phases build against. Alpha 1 (auth + echo) is delivered; what it decided is binding in [DOMAIN_RULES.md](DOMAIN_RULES.md) and described in [ARCHITECTURE.md](ARCHITECTURE.md), so those entries here are one line each. Everything else is the plan for the phases that follow, in [mvp_alpha2.md](mvp_alpha2.md) … [mvp_release.md](mvp_release.md). The decision numbers are stable: the phase documents, DOMAIN_RULES and `scripts/gen_domain_rules.py` cite them by number.

## Project Essence

**Virtual Wife** — an AI character (Samantha Lambarquni) that communicates naturally, remembers conversations, generates media, takes measured initiative, and uses a stable personal style. The model trigger word is `smlq_sfw`; the character brief is [character_spec.md](character_spec.md).

The system is a Telegram userbot first. A regular Telegram account authenticates with QR, phone code, and optional 2FA, so session data must be treated as a secret. Local LLM inference is used for text and embeddings; no hosted LLM API is part of the MVP contract.

## Bounded contexts

Four contexts, one `smlq_sfw` process for every MVP phase, talking through `aw::tobus::InProcessBus`. A later split into processes changes only the bus transport and the deployment wiring.

- **Channel**: Telegram/TDLib adapters. Translates TDLib updates into events and executes typed commands. No personality or business decisions.
- **Brain**: the only smart component. Consumes events, loads memory, builds prompts, calls services, decides whether to act, publishes commands.
- **External Services**: HTTP adapters for llama.cpp, ComfyUI and the TTS sidecar; each has deadlines, bounded retries and typed responses.
- **Infrastructure**: `aw::tpl` coroutine scheduling, `aw::tobus` event delivery, configuration, storage, logging, metrics, health.

The event suffixes are semantic: `Event` is a fact, `Command` orders an action. `Request`/`Response` are a method's parameter and return value, never a bus message (decision 7). Command topics such as `channel.telegram` exist only for a network transport; in-process delivery is type-safe.

## Decisions

Limits are MVP defaults and become configuration values only where stated.

### Delivered in Alpha 1 — binding text elsewhere

| # | Decision | Binding text |
|---|---|---|
| 1 | **Authentication** — TDLib's authorization state machine. The login is chosen in `config.json`, never by what goes wrong at runtime: an empty `telegram.phone` answers `WaitPhoneNumber` with `requestQrCodeAuthentication`; a set one sends `setAuthenticationPhoneNumber`, and `WaitCode → WaitPassword → Ready` run through the injected input provider. A rejected number is terminal with the setting named; a malformed one is rejected at load by name, never by value. | [DEPLOYMENT § First-time login](DEPLOYMENT.md#first-time-login), RULE-ACCESS-07 |
| 2 | **Chat scope** — `chatTypePrivate` only, from the owner allowlist (the husband plus Telegram contacts, kept current through `updateUser` and rebuilt on every re-authorisation). A chat's and a sender's kind are what `updateNewChat` / `updateUser` said, never a guess from the id; a bot or deleted account is rejected even where the allowlist admits it. Groups and channels stay disabled until RC 2. | RULE-ACCESS-01…06, RULE-CHAT-03/04/12 |
| 3 | **Rate limiting** — token buckets on the injected steady clock: inbound per sender, `sendMessage` per chat, a process-wide outbound ceiling; a TDLib flood-wait pauses outbound for the stated duration and is never retried in a tight loop. | RULE-RATE-00…07, [CONFIGURATION](CONFIGURATION.md#keys) |
| 4 | **Message filters** — outgoing, non-text, non-private, non-allowlisted and pre-watermark messages are dropped; the channel owns Telegram's 4096 limit (longer text is split on a character boundary, the first part the reply); empty or attachment-bearing commands are rejected whole. Every outbound refusal is one log line with `trace_id`, `chat_id` and a stable `core::ErrorCode`. | RULE-CHAT-01…11, RULE-CONTENT-01…06 |
| 5 | **Loop detection** — the channel drops `is_outgoing_` and sender-self messages and remembers the last 128 `(chat_id, message_id)` pairs for 10 minutes; the channel cache is the only idempotency guard, so Brain keeps none. | RULE-CHAT-01/02/10 |
| 6 | **Startup backlog** — the watermark is cut when the session becomes ready, in Telegram's own seconds (the `unix_time` option TDLib reports); no host clock takes part. A message dated strictly before it is dropped. No `getChats` is issued. | RULE-CHAT-08/09 |
| 7 | **Bus kinds** — `aw::tobus::InProcessBus` for every MVP phase; `publish` is fire-and-forget and `drain()` the shutdown/test quiescence point. The bus carries exactly an *event* (`…Event`, any number of consumers) and a *command* (`…Command`, exactly one executor). A *query* — anything whose caller needs the answer — is a coroutine method on a `core` interface the owning domain implements (`Task<std::expected<Response, Error>>`, cancellation token, `trace_id` in the request), never a `…Request`/`…Response` pair on the bus. `ExternalServiceErrorEvent` stays an event. | [ARCHITECTURE § Domain Boundaries](ARCHITECTURE.md#domain-boundaries) |
| 26 | **Concurrency** — `HandlerRunner` keeps a handler's work in `message_id` order per chat, taken only after the bus's `drain()` says the burst is queued, and bounds it with `HandlerLimits{max_inflight = 32, max_queue_per_chat = 8}`; overflow is a `Warn` with the dropped `trace_id`. The Alpha 2 generation cap rides on the same `max_inflight`. | RULE-RATE-08/09, [ARCHITECTURE § Constructor Injection](ARCHITECTURE.md#constructor-injection-and-the-composition-root) |

### Still open — built by the phase that needs them

8. **Scaling trigger** — one process until either sustained CPU/memory isolation or deployment availability requires a split: 70 % CPU or 80 % memory for 15 minutes, or one bounded context needs an independent restart. Event types and interfaces stay unchanged; a compiled `aw::tobus` transport is selected through `EventBusConfig` only after an ADR.
9. **CMake style** — root CMake with `add_subdirectory(lib/...)` / `add_subdirectory(app)`; modules register through `aw_smlq_sfw__add_domain`; every dependency, `tpl` and `tobus` included, is a Conan requirement turned into an imported target — never `add_subdirectory` or FetchContent.
10. **Testing** — Catch2 v3 through the root CMake; unit-test filters, event traits, prompt/schema validation, storage queries and rate limits; integration-test a fake TDLib update stream and fake HTTP services. A real TDLib/ComfyUI/LLM smoke test is a separately labelled, secret-bearing job.
11. **CI/CD** — the shared GitHub Actions workflows with the repository's `make lint` / `build` / `test` / `coverage`. Clang 22/libc++, GCC 15 and MSVC presets; no Clang 18 job. Deployment is manual after review, with no automatic Telegram session migration.
12. **Repository structure** — `app/` + `lib/<layer>/<module>/`, resolved; see [ARCHITECTURE § Directory Structure](ARCHITECTURE.md#directory-structure).
13. **Primary storage** — SQLite 3.45+ with WAL, foreign keys, `busy_timeout=5000`, one writer transaction at a time. `IMemoryStore` stays independent so PostgreSQL 16 + pgvector can replace it if the scaling trigger is reached.
14. **Vector search** — 768-dimensional float32 embeddings as a BLOB; cosine similarity in the memory module over a bounded candidate set: top 32 candidates, top 8 returned, wrong-dimension vectors rejected. pgvector with HNSW is the later scale option.
15. **Embedding model** — `nomic-embed-text-v1.5` GGUF served by llama.cpp with `/v1/embeddings`, mean pooling, dimension 768. Generation stays on Qwen3-VL-8B, so generation quality and embedding-index compatibility never couple.
16. **Memory retention** — imported messages 365 days by default, user facts until deleted, prompts from the newest 24 messages plus semantic results. A nightly job deletes expired raw messages only when `MEMORY_RETENTION_DAYS` is set below 365.
17. **Incremental ingestion** — Telegram JSON export records, normalised to UTC, committed in batches of 500. `import_cursor(source, file_hash, last_record_key)` makes retries idempotent; the unique `(source_chat_id, source_message_id)` key prevents duplicates. Embeddings are queued after the message transaction and retried independently.
18. **Mood model** — bounded state `{valence: -1..1, arousal: 0..1, energy: 0..1}` plus labels `sad` / `neutral` / `happy`. Updated at most once per accepted user message with a deterministic clamped delta; the LLM may suggest a delta, Brain validates and clamps it.
19. **Proactive frequency** — a scheduler every 60 seconds plus immediate event triggers; per-chat cooldown 6 hours, daily budget 2 messages, quiet hours 22:00–08:00 local time, overridable by the owner.
20. **Digital twin source** — an owner-opted-in corpus from imported Telegram JSON and manually approved examples only. Versioned style profile; phone numbers, tokens and third-party private chats are redacted before examples reach a prompt. No automatic learning from arbitrary conversations.
21. **Proactive balance** — Brain passes cooldown, daily budget, quiet hours, recent user activity and duplicate-content checks before publishing `ProactiveIntentEvent`. Suppressed attempts are metrics, not retries.
22. **Mood to response** — the Prompt Builder maps valence/arousal/energy to a small style instruction; mood never overrides safety, user intent or factual context. Mood transitions are stored as structured data so a bad model response cannot mutate state.
23. **Prompt budget** — llama.cpp `n_ctx=8192`, `n_predict=1024`; 1,200 tokens system/personality, 800 current message, 2,200 semantic memory/facts, 2,000 recent conversation, 700 task instructions, 1,100 output. Whole messages are truncated from the oldest end and `prompt_tokens` / `truncated=true` recorded.
24. **LLM errors** — connect timeout 2 s, total timeout 45 s, at most two retries (250 ms, then 1 s) for connection failures, 408, 429 and 5xx only; never for 4xx schema errors. Emit `LLM_UNAVAILABLE`, `LLM_TIMEOUT` or `LLM_INVALID_RESPONSE`, preserve `trace_id`, publish a short fallback command.
25. **LLM response format** — `/v1/chat/completions` with `response_format` JSON schema (§ LLM response schema). The accepted object is `{reply: string, actions: [{kind: "none"|"image"|"voice", prompt?: string}]}`; `reply` is 1–4096 UTF-8 characters, `actions` at most 4 items, additional properties rejected, no prose around the JSON.
27. **Model lifecycle** — models mounted read-only, one configured model loaded at startup, a readiness check exposed, in-flight requests drained before a container is replaced. Model files are versioned by SHA-256 and changed only through an explicit deployment; no hot swap inside the process.
28. **TTS** — a Russian-capable Piper voice behind a small HTTP sidecar implementing `POST /v1/audio/speech` and returning OGG/Opus bytes; `voice`, `speed` (0.5–2.0) and text limits are the adapter's. The engine stays replaceable.
29. **ComfyUI workflows** — versioned JSON templates. `POST /prompt` keeps the `prompt_id`; poll `/history/{prompt_id}`; fetch through `/view?filename=...&subfolder=...&type=output`. Allowlisted node inputs and a 1024×1024 ceiling are validated before submission.
30. **Web scraping** — configured RSS feeds every 15 minutes and explicit public URLs on demand; 10 s fetch deadline, 1 MiB body limit, per-source 60-minute deduplication. No unrestricted crawler.
31. **Content filtering** — HTTPS and configured hosts only; title/summary/content parsed, scripts stripped, text capped at 12,000 UTF-8 characters, canonical URLs hashed, then a relevance/duplicate filter before `WebContentEvent`.
32. **TTS caching** — key SHA-256 of `(voice, speed, text, engine_version)`; at most 2,000 entries and 2 GiB; atomic temp-file rename. Misses and evictions are metrics; secrets never enter the key.
33. **Photo generation balance** — an image needs a user request, an approved proactive intent or an explicit workflow; 4 jobs per hour and one active job per chat; 10-minute ComfyUI timeout, failed jobs cancelled/purged where supported.
34. **Metrics** — Prometheus on a localhost-bound endpoint: message/event counters, send success/failure, per-service request/error/timeout counters, e2e and LLM-generation latency, prompt tokens, bus handler failures, memory-search latency, SQLite busy/errors, queue depth, proactive suppression, TTS cache hit ratio, uptime. Labels bounded (`module`, `operation`, `result`, `service`); never chat or user ids.
35. **Production readiness** — health/readiness, graceful SIGINT/SIGTERM drain, structured logs, secret validation, mode `0700` for session data, SQLite backup rotation (7 daily + 4 weekly), resource limits, pinned third-party image/model/dependency versions, CI artifacts, migration checks, an operator runbook. One process until decision 8's trigger.
36. **Explicit media** — explicit/NSFW photo generation is the husband's alone: on his request, never a contact's and never a proactive intent, refused otherwise with the rule named. RULE-CONTENT-08; lands with RC 1 behind a `core` seam that receives the sender's identity from the message.

## Contracts on paper

Not yet in `core/`; each lands as compiling code with its first caller (Alpha 2, Beta 1, RC 1), never ahead of it as a stub.

- **LLM (Alpha 2)** — `ILLMClient::generate(GenerateRequest, CancellationToken) -> Task<std::expected<GenerateResponse, Error>>` and `embed(EmbeddingRequest, CancellationToken) -> Task<std::expected<EmbeddingResponse, Error>>`: queries, not bus messages (decision 7). There is no generic `IExternalService`; each service gets its own typed interface — `ILLMClient`, `ITTSClient`, `IImageClient`.
- **Memory (Beta 1)** — `core::storage::IMemoryStore`, SQLite behind it.
- **Voice, image, web (RC 1)** — `ITTSClient`, `IImageClient` and an HTTP client.
- **`ProactiveIntentEvent` (Beta 2)** — `reason` + `due_at`, `trace_id` first, added to `events/channel.hpp` by the phase that publishes it.
- **Telegram management (RC 2)** — contact import/delete, block list, group creation and membership, pin/delete/edit/forward, upload/download, profile, public-chat and message search: each isolated behind a Channel management command, verified against the pinned TDLib release's generated names at build time, subject to flood-wait handling.

## SQLite schema

`db_data/memory.sqlite3`, migrations through `PRAGMA user_version`.

```sql
CREATE TABLE conversation_messages (
  id INTEGER PRIMARY KEY,
  chat_id INTEGER NOT NULL,
  message_id INTEGER NOT NULL,
  sender_user_id INTEGER NOT NULL,
  direction TEXT NOT NULL CHECK (direction IN ('in','out')),
  text TEXT NOT NULL,
  created_at TEXT NOT NULL,
  embedding BLOB,
  embedding_dim INTEGER,
  source TEXT NOT NULL DEFAULT 'live',
  UNIQUE(chat_id, message_id)
);
CREATE INDEX conversation_messages_chat_time
  ON conversation_messages(chat_id, created_at DESC);

CREATE TABLE facts (
  id INTEGER PRIMARY KEY,
  chat_id INTEGER NOT NULL,
  key TEXT NOT NULL,
  value TEXT NOT NULL,
  confidence REAL NOT NULL CHECK(confidence >= 0 AND confidence <= 1),
  source_message_id INTEGER,
  updated_at TEXT NOT NULL,
  UNIQUE(chat_id, key)
);

CREATE TABLE embeddings (
  message_row_id INTEGER PRIMARY KEY REFERENCES conversation_messages(id) ON DELETE CASCADE,
  model TEXT NOT NULL,
  dimension INTEGER NOT NULL CHECK(dimension = 768),
  vector BLOB NOT NULL,
  created_at TEXT NOT NULL
);

CREATE TABLE import_cursor (
  source TEXT PRIMARY KEY,
  file_hash TEXT NOT NULL,
  last_record_key TEXT,
  updated_at TEXT NOT NULL
);

CREATE TABLE mood_state (
  chat_id INTEGER PRIMARY KEY,
  valence REAL NOT NULL,
  arousal REAL NOT NULL,
  energy REAL NOT NULL,
  updated_at TEXT NOT NULL
);
```

## LLM response schema

`/v1/chat/completions` asks for this schema with `temperature=0.7`, `top_p=0.9`, `max_tokens=1024`:

```json
{
  "type": "object",
  "additionalProperties": false,
  "required": ["reply", "actions"],
  "properties": {
    "reply": {"type": "string", "minLength": 1, "maxLength": 4096},
    "actions": {
      "type": "array", "maxItems": 4,
      "items": {
        "type": "object", "additionalProperties": false,
        "required": ["kind"],
        "properties": {
          "kind": {"type": "string", "enum": ["none", "image", "voice"]},
          "prompt": {"type": "string", "maxLength": 512}
        }
      }
    }
  }
}
```

## Data and runtime paths

| Path | Purpose |
|---|---|
| `data/tdlib_db/` | TDLib session and Telegram cache (config: `telegram.tdlib_db_path`) |
| `data/user/` | downloaded and generated media |
| `data/models/` | pinned GGUF generation and embedding models |
| `db_data/memory.sqlite3` | conversation, facts, embeddings, cursors |
| `ComfyUI-Shared/workflows/` | versioned ComfyUI JSON workflows |
