# smlq_sfw Project Context

> Architecture and implementation decisions for the documentation review. This document records the research baseline; it does not generate source code or project files.

## MVP Phases Navigation

| Phase | File | Goal |
|---|---|---|
| **Infra (Phase 0)** | [mvp_infra.md](mvp_infra.md) | Scaffold, Docker, CI, configuration, and tooling |
| **Alpha 1** | [mvp_alpha1.md](mvp_alpha1.md) | Auth + Echo Bot |
| **Alpha 2** | [mvp_alpha2.md](mvp_alpha2.md) | LLM Replies |
| **Beta 1** | [mvp_beta1.md](mvp_beta1.md) | Cross-session Memory + Search |
| **Beta 2** | [mvp_beta2.md](mvp_beta2.md) | Initiative, Emotions, Personality |
| **RC 1** | [mvp_rc1.md](mvp_rc1.md) | Photo, Voice, Web Content |
| **RC 2** | [mvp_rc2.md](mvp_rc2.md) | User/Group Management + Moderation |
| **Release** | [mvp_release.md](mvp_release.md) | Full Feature Set |

## Project Essence

**Virtual Wife** — an AI character (Samantha Lambarquni) that communicates naturally, remembers conversations, generates media, takes measured initiative, and uses a stable personal style. The model trigger word is `smlq_sfw`.

The system is a Telegram userbot first. A regular Telegram account authenticates with QR, phone code, and optional 2FA, so session data must be treated as a secret. Local LLM inference is used for text and embeddings; no hosted LLM API is part of the MVP contract.

## Bounded Contexts

The system has four bounded contexts. During all MVP phases they run in one `smlq_sfw` process and communicate through `aw::tobus::InProcessBus`. A later split into processes changes only the bus transport and deployment wiring.

- **Channel**: Telegram/TDLib adapters. It translates TDLib updates into events and executes typed commands. It contains no personality or business decisions.
- **Brain**: the only smart component. It consumes events, loads memory, builds prompts, calls services, decides whether to act, and publishes commands.
- **External Services**: HTTP adapters for llama.cpp, ComfyUI, and the TTS sidecar; each has deadlines, bounded retries, and typed responses.
- **Infrastructure**: `aw::tpl` coroutine scheduling, `aw::tobus` event delivery, configuration, storage, logging, metrics, and health endpoints.

## System Architecture

```mermaid
graph TB
    subgraph Services[External processes]
        LLM[llama-server :6969]
        Comfy[ComfyUI HTTP]
        TTS[TTS HTTP sidecar]
    end
    subgraph App[smlq_sfw single process]
        Bus[aw::tobus::InProcessBus]
        TG[Telegram Channel / TDLib]
        Brain[Brain]
        Clients[HTTP service adapters]
        Store[SQLite memory store]
        TG --> Bus
        Bus --> Brain
        Brain --> Bus
        Brain --> Clients
        Brain --> Store
        Clients --> LLM
        Clients --> Comfy
        Clients --> TTS
    end
```

The event suffixes remain semantic: `Event` is a fact, `Request` expects a response, `Response` answers a request, and `Command` orders an action. Command topics use names such as `channel.telegram`; in-process delivery is type-safe and does not require a topic string.

## Resolved decisions (1–35)

These decisions replace the former open-question list. Limits are defaults for MVP and are configuration values only where stated.

1. **Authentication** — use TDLib's authorization state machine. On `authorizationStateWaitPhoneNumber`, first call `requestQrCodeAuthentication`; fall back to `setAuthenticationPhoneNumber`, `checkAuthenticationCode`, and `checkAuthenticationPassword` for phone/SMS/2FA. Persist TDLib state under `data/tdlib_db`. The integration pattern is TDLib's own — `ClientManager::send(function)` with a client id and a blocking `receive(timeout)` on one thread — while the production adapter owns input and secrets behind the `ITdClient` seam. **Implemented (2026-12):** the choice is `config.json`, not a runtime fallback. An empty `telegram.phone` (the default) answers `WaitPhoneNumber` with `requestQrCodeAuthentication`; a set one sends `setAuthenticationPhoneNumber`, and `WaitCode → WaitPassword → Ready` run through the injected input provider, covered by one test. A number Telegram rejects is terminal with the setting named; a malformed one is rejected at load by name, never by value.
2. **Chat scope** — Alpha 1 accepts direct private chats only (`chatTypePrivate`), and only messages from the configured owner allowlist: the husband, plus the Telegram contacts, which are kept current through `updateUser` (`is_contact`) and rebuilt on every re-authorisation, so a removed contact loses access without a restart. Groups and channels remain disabled until RC 2; this prevents accidental broadcasts during the userbot bootstrap. **Where the facts come from (override, 2026-12):** the chat's type is what TDLib said in `updateNewChat` and the sender's what it said in `updateUser`; TDLib guarantees both before the id appears in any message, so a message whose chat or sender the channel has not been told about is rejected until they are, and nothing is inferred from an id's sign or range — the earlier `chat_id > 0` test was a guess about TDLib's encoding that also admitted bots. A bot or a deleted account is rejected even where the allowlist admits it, the husband included: a bot that is a contact would answer every reply with a message of its own. The pin is about contact status, not reachability.
3. **Rate limiting** — use a per-chat token bucket of 1 message per 3 seconds with burst 2, plus a process-wide outgoing ceiling of 20 messages per minute. TDLib flood-wait errors pause the affected bucket for the returned wait duration and are never retried in a tight loop.
4. **Message filters** — drop updates without `updateNewMessage`/`message`, outgoing messages (`message::is_outgoing_`), non-text content until its phase, service messages, chats outside the owner/private allowlist, and messages older than the startup watermark. Media is extracted only when the phase explicitly enables it. **Outgoing text** (override, 2026-12): the channel owns Telegram's 4096-character limit for every publisher — a longer text is sent as consecutive messages cut on a character boundary, the first carrying the reply; a command with empty text or with attachments is rejected whole with `channel_send_fail`, never sent in part. The echo of a message at the limit is therefore delivered in two messages, and an LLM reply (decision 25, capped at 4096) never needs splitting. **Refusals** (override, 2026-12): a command on the bus has no return value, so every outbound refusal is one log line with `trace_id`, `chat_id` and a stable `core::ErrorCode` — `channel_auth_fail` for a channel not yet authorised, `channel_send_fail` for a command rejected as unsendable or issued before the client exists, `channel_rate_limit` for a limiter drop — and a function that can fail returns `std::expected<T, core::Error>` with the same `trace_id`; the mechanism is in [ARCHITECTURE § Event Flow](ARCHITECTURE.md#event-flow-alpha-1).
5. **Loop detection** — the Channel records the account's own user id from `getMe`; it drops `is_outgoing_` and sender-self messages, and remembers the last 128 `(chat_id, message_id)` pairs it published for 10 minutes (oldest evicted first, on the injected steady clock), dropping a duplicate before it is published. **The channel cache is the only idempotency guard (override, 2026-12):** every path TDLib can deliver an update through ends in that one filter ahead of the publish, and the bus hands each `MessageReceivedEvent` to Brain once, so a second cache in Brain would guard an input it does not have.
6. **Startup backlog** — establish a UTC startup watermark before subscribing to business handlers. Existing updates are acknowledged and stored only when historical ingestion is enabled; Alpha 1 never replies to them. The channel cuts the watermark when the session becomes ready — not at `start()`, so a QR login of any length leaves its own backlog behind it — in Telegram's own seconds: the `unix_time` option TDLib reports (its estimate of the server clock, re-sent when the offset moves), which is the clock every `date_` is cut from. No host wall clock takes part, so a host that runs ahead or behind drops nothing live and answers no backlog; a message dated before the watermark is dropped. It issues no `getChats` at all, which is a diagnostic call, not a backlog-processing mechanism.
7. **Container transport** — use `aw::tobus::InProcessBus` for every MVP phase. Its `publish` is fire-and-forget, handlers receive `Task<void>` and run on the `aw::tpl` pool, and `drain()` is the shutdown/test quiescence point. Do not enable network transports before measured need. **Kinds of interaction (override, 2026-12):** the bus carries exactly two kinds — an *event* (a fact; `…Event`, any number of consumers, the publisher does not wait) and a *command* (an order; `…Command`, exactly one executor). A *query* — anything whose caller needs the answer — is a coroutine method on a `core` interface that the owning domain implements (`Task<std::expected<Response, Error>>`, cancellation token, `trace_id` in the request), never a `…Request`/`…Response` pair on the bus: a one-way bus would need a correlation map and a promise per call to answer, which is an RPC mechanism built where `co_await` already gives one. The `…Request`/`…Response` structs earlier drafts of this document and the phase docs listed as events (`GenerateReplyRequest/Response`, `SearchMemoryRequest/Response`, `GenerateImageRequest/Response`, `SynthesizeSpeechRequest/Response`) are method parameters, not bus messages. `ExternalServiceErrorEvent` stays an event: "the TTS was down at 12:03" is a fact worth metrics and a log without a caller waiting on it.
8. **Scaling trigger** — keep one process until either sustained CPU/memory isolation or deployment availability requires a split: 70% CPU or 80% memory for 15 minutes, or one bounded context needs an independent restart/deployment. The event types and interfaces stay unchanged; select a compiled `aw::tobus` transport through `EventBusConfig`/`EventBusFactory` only after an ADR.
9. **CMake style** — keep the root CMake project and its `add_subdirectory(lib/...)` / `add_subdirectory(app)` structure. Use `aw_smlq_sfw__add_domain` for module static libraries and their Catch2 tests. Every dependency, `tpl` and `tobus` included, is a Conan requirement that `make deps` turns into an imported target (`aw::aw_tpl`, `aw::aw_tobus`, `Td::TdStatic`, …) — never `add_subdirectory` or FetchContent — so the siblings' headers are system headers and a consumer never rebuilds them. The actual targets are `smlq_sfw`, `smlq_sfw_app`, and `smlq_sfw::<module>`.
10. **Testing** — reuse the existing root CMake/Conan Catch2 v3 setup and `Catch2::Catch2WithMain` targets. Unit-test filters, event traits, prompt/schema validation, storage queries, and rate limits; integration-test a fake TDLib update stream and fake HTTP services. A real TDLib/ComfyUI/LLM smoke test is a separately labelled, secret-bearing job.
11. **CI/CD** — use the existing shared GitHub Actions PR workflows with the repository's current `make lint`, `make build`, `make test`, and coverage commands. Keep Clang 22/libc++, Clang 22/libstdc++, GCC 15, and MSVC presets; add no Clang 18 job. Deployment remains manual after review, with no automatic Telegram session migration.
12. **Repository structure** — choose between the two options below during review. Until then, contracts are path-independent and no implementation path is normative.
13. **Primary storage** — use SQLite 3.45+ with WAL, foreign keys, `busy_timeout=5000`, and one writer transaction at a time for the single-process MVP. It avoids an extra database container and gives durable local backups. Keep `IMemoryStore` independent so PostgreSQL 16 + pgvector can replace it if the scaling trigger is reached.
14. **Vector search** — store 768-dimensional float32 embeddings as a BLOB in SQLite and compute cosine similarity in the memory module over a bounded candidate set. Use top 32 candidates, return top 8, and reject vectors with the wrong dimension. This is deterministic and has no unverified SQLite vector extension; pgvector with `vector(768)` and HNSW is the later scale option.
15. **Embedding model** — use a separate `nomic-embed-text-v1.5` GGUF model served by llama.cpp with `/v1/embeddings`, mean pooling, and dimension 768. Generation stays on Qwen3-VL-8B. Separate models prevent generation quality and embedding index compatibility from being coupled.
16. **Memory retention** — retain all imported messages for 365 days by default, retain user facts until explicitly deleted, and build prompts from the newest 24 messages plus semantic results. A nightly retention job deletes expired raw messages only when `MEMORY_RETENTION_DAYS` is set lower than 365.
17. **Incremental ingestion** — accept Telegram JSON export records, normalize them to UTC, and commit each file in batches of 500. `import_cursor(source, file_hash, last_record_key)` makes retries idempotent; the unique `(source_chat_id, source_message_id)` key prevents duplicates. Embeddings are queued after the message transaction and are retried independently.
18. **Mood model** — use an explicit bounded state `{valence: -1..1, arousal: 0..1, energy: 0..1}` plus labels `sad`, `neutral`, `happy`. Update at most once per accepted user message with a deterministic delta clamped to the ranges; the LLM may suggest a delta but Brain validates and clamps it.
19. **Proactive frequency** — evaluate a scheduler every 60 seconds and event triggers immediately, with a per-chat cooldown of 6 hours, a daily budget of 2 messages, and quiet hours 22:00–08:00 local time. The owner can override quiet hours explicitly.
20. **Digital twin source** — use only an owner-opted-in corpus from imported Telegram JSON and manually approved examples. Store a versioned style profile and redact phone numbers, tokens, and third-party private chats before examples reach a prompt. No automatic learning from arbitrary conversations.
21. **Proactive balance** — Brain must pass cooldown, daily budget, quiet-hours, recent-user-activity, and duplicate-content checks before publishing `ProactiveIntentEvent`. Suppressed attempts are metrics, not retries.
22. **Mood to response** — Prompt Builder maps valence/arousal/energy to a small style instruction and never lets mood override safety, user intent, or factual context. Store mood transitions as structured data so a bad model response cannot mutate state directly.
23. **Prompt budget** — configure llama.cpp `n_ctx=8192`, reserve `n_predict=1024`, and allocate 1,200 tokens to system/personality, 800 to the current message, 2,200 to semantic memory/facts, 2,000 to the recent conversation, 700 to task instructions, and 1,100 to output. Truncate whole messages from the oldest end and record `prompt_tokens`/`truncated=true`.
24. **LLM errors** — set connect timeout 2 seconds, total timeout 45 seconds, and retry at most twice with 250 ms then 1 s backoff only for connection failures, 408, 429, and 5xx. Do not retry 4xx schema errors. Emit `LLM_UNAVAILABLE`, `LLM_TIMEOUT`, or `LLM_INVALID_RESPONSE`, preserve `trace_id`, and publish a short fallback command to the user.
25. **LLM response format** — call llama.cpp's OpenAI-compatible `/v1/chat/completions` with `response_format` JSON schema. The accepted object is `{reply:string, actions:[{kind:"none"|"image"|"voice", prompt?:string}]}`, `reply` is 1–4096 UTF-8 characters, `actions` has at most 4 items, and additional properties are rejected. Brain strips no arbitrary prose; invalid JSON is an error.
26. **Concurrency** — serialize work per `chat_id` and cap generation at 2 concurrent requests process-wide. `aw::tpl::threading::tasks::Task`, `TaskGroup`, `co_spawn(..., ErrorHandler)`, and `when_all` are the approved primitives; cancellation uses `CancellationTokenSource` for shutdown and per-request deadlines. **Implemented (2026-12):** `HandlerRunner` keeps a handler's work in arrival order per chat (a queue sorted by `message_id`, taken only after the bus's `drain()` says the burst is queued) and bounds it with `HandlerLimits{max_inflight = 32, max_queue_per_chat = 8}`; overflow is a `Warn` with the dropped message's `trace_id`. The generation cap is the reply pipeline's own limit and rides on the same `max_inflight`.
27. **Model lifecycle** — mount models read-only, load one configured model at startup, expose a readiness check, and drain in-flight requests before replacing the container. Model files are versioned by SHA-256 and changed through an explicit deployment, so there is no hot swap inside the process.
28. **TTS** — use a Russian-capable Piper voice behind a small HTTP sidecar implementing the project contract `POST /v1/audio/speech` and returning OGG/Opus bytes. The adapter has `voice`, `speed` (0.5–2.0), and `text` limits; the engine remains replaceable because Piper's native interface is a process/stream interface rather than a stable HTTP API.
29. **ComfyUI workflows** — store versioned JSON workflow templates. Submit `POST /prompt` and retain the returned `prompt_id`; poll `/history/{prompt_id}` until completion, then fetch output through `/view?filename=...&subfolder=...&type=output`. Validate allowlisted node inputs and a 1024×1024 pixel ceiling before submission.
30. **Web scraping** — permit configured RSS feeds every 15 minutes and explicit public URLs on demand, with a 10-second fetch deadline, 1 MiB body limit, and per-source 60-minute deduplication window. There is no unrestricted crawler in MVP.
31. **Content filtering** — accept only HTTPS and configured RSS/public hosts, parse title/summary/content, strip scripts, cap extracted text at 12,000 UTF-8 characters, hash canonical URLs, and pass the result through a relevance/duplicate filter before storing or publishing `WebContentEvent`.
32. **TTS caching** — cache audio by SHA-256 of normalized `(voice, speed, text, engine_version)`, cap entries at 2,000 and total size at 2 GiB, and use atomic temp-file rename. Cache misses and evictions are metrics; secrets never enter the key.
33. **Photo generation balance** — image commands require a user request, an approved proactive intent, or an explicit workflow. Cap generation at 4 jobs per hour and one active job per chat; enforce a 10-minute ComfyUI job timeout and cancel/purge failed jobs where supported.
34. **Metrics** — expose Prometheus metrics on a localhost-bound HTTP endpoint: message/event counters, send success/failure, per-service request/error/timeout counters, e2e latency histograms, LLM generation latency, prompt token gauges, bus handler failures, memory search latency, SQLite busy/errors, queue depth, proactive suppression, TTS cache hit ratio, and process uptime. Labels are bounded (`module`, `operation`, `result`, `service`); never label by chat or user id.
35. **Production readiness** — require health/readiness, graceful SIGINT/SIGTERM drain, structured logs, secret validation, file permissions 0700 for TDLib/session data, SQLite backup rotation (7 daily + 4 weekly), resource limits, pinned image/model/dependency versions, CI artifacts, migration/version checks, and an operator runbook. Keep one process until the scaling trigger in decision 8 is met.
36. **Explicit media** — explicit/NSFW photo generation is the husband's alone: authorised on his request, never on a contact's and never on a proactive intent, and refused otherwise with the rule named. It is `RULE-CONTENT-08` in [DOMAIN_RULES.md](DOMAIN_RULES.md) and lands with RC 1's image flow, behind a `core` seam that receives the sender's identity from the message — no code before that phase.

## Core contracts

### Event types

All event structures are C++23 value types under `aw::smlq_sfw::core::channel` ([lib/core/include/core/events/](../lib/core/include/core/events/)). They contain only standard-library data and are therefore usable by `InProcessBus`; network transports add `aw::tobus::EventTraits` with a stable name and JSON codec. Every one starts with `trace_id`, checked by `static_assert(events::HasTraceFirst<T>)`. The snippets below mirror the headers; a later phase that changes one changes the header and this block together.

```cpp
#include "core/channel/message.hpp"
#include "core/events/envelope.hpp"

namespace aw::smlq_sfw::core {

using UserId    = std::int64_t;
using ChatId    = std::int64_t;
using MessageId = std::int64_t;
using TraceId   = std::string;         /* exactly 16 lowercase hex; produced only by the sources in core/trace_id.hpp */
using Timestamp = std::chrono::sys_time<std::chrono::milliseconds>;

/* A message that passed the channel's filter: private, not self-sent, text-only, from a user sender. The struct
   carries no flag or list for what never varies — a phase that lifts one of those rules adds the field with its
   producer. received_at is the message's own TDLib date (UTC), the ordering and retention key. */
struct IncomingMessage {
    ChatId chat_id{};
    MessageId message_id{};
    UserId sender_user_id{};
    Timestamp received_at;
    std::string text;
};

struct OutgoingMessage {
    ChatId chat_id{};
    std::string text;
    std::optional<MessageId> reply_to_message_id;
    std::vector<Attachment> attachments;   /* MediaKind + path/URL; the channel rejects a command carrying any */
};

} // namespace aw::smlq_sfw::core

namespace aw::smlq_sfw::core::channel {

/* Events — facts a channel publishes; any number of consumers. */
struct MessageReceivedEvent { TraceId trace_id; IncomingMessage message; };
struct ChannelErrorEvent   { TraceId trace_id; ErrorCode code; std::string message; };  // terminal, once per channel
struct ChannelStoppedEvent { TraceId trace_id; };                                       // orderly: publishes and accepts nothing more

/* Commands — orders Brain publishes for the channel to execute; exactly one subscriber each. */
struct SendMessageCommand { TraceId trace_id; OutgoingMessage message; };
struct SendTypingCommand  { TraceId trace_id; ChatId chat_id{}; };

} // namespace aw::smlq_sfw::core::channel
```

`ProactiveIntentEvent` (Beta 2, `reason` + `due_at`) does not exist yet; it is added to `events/channel.hpp` by the phase that publishes it, with the same `trace_id`-first shape.

### Interfaces

```cpp
/* Lifecycle only. Traffic crosses the boundary on the event bus: a channel publishes MessageReceivedEvent and
   ChannelErrorEvent and subscribes to SendMessageCommand / SendTypingCommand, so every outbound message is visible
   on the bus exactly once. The shutdown order is the composition root's: stop_accepting() → (root stops every
   consumer and drains the bus) → stop(). */
class IChannel {
public:
    virtual ~IChannel() = default;
    virtual aw::tpl::threading::tasks::Task<void> start() = 0;
    virtual aw::tpl::threading::tasks::Task<void> stop() = 0;
    virtual void stop_accepting() = 0;
};
```

A handler has the real `tobus` signature `aw::tobus::EventHandler<T>`, which is `std::function<aw::tpl::threading::tasks::Task<void>(const T&)>`. Publishing uses `IEventBus::publish(event)`, subscribing uses `bus.subscribe<T>(handler)` and retains the move-only RAII `Subscription`. `InProcessBus` delivers asynchronously, gives no ordering guarantee, and reports handler failures through `EventBusConfig::on_error`; callers use `co_await bus.drain()` for quiescence. In Brain a feature never subscribes by hand: it is a `Handler<T>` added to the `Orchestrator`, which owns the subscription and the ordered `stop()`.

**Target design (RC 1, not yet in `core/`).** External HTTP calls (llama.cpp, ComfyUI, TTS, web) are queries on injected interfaces, never `…Request`/`…Response` pairs on the bus (decision 7). The LLM one is planned, not yet in the tree: `ILLMClient::generate(GenerateRequest, CancellationToken) -> Task<std::expected<GenerateResponse, Error>>`, declared by Alpha 2 ([mvp_alpha2.md](mvp_alpha2.md) § Target Modules & Interfaces) together with its implementation and fake. There is no generic `IExternalService` with a JSON payload: each service gets its own typed interface — `ILLMClient`, `ITTSClient`, `IImageClient` as the phase documents name them.

The cancellation types live in `aw::tpl::threading`: `CancellationToken` observes cancellation and `CancellationTokenSource` owns `cancel()`/`cancel_after()`; both are real public types in `aw/tpl/threading/cancellation_token*.hpp`. Channel implementations wrap TDLib `td_api::Function` calls and never expose `td::ClientManager` to Brain.

### TDLib boundary

The production adapter follows the valid calls as TDLib documents them: `setTdlibParameters`, `requestQrCodeAuthentication`, `setAuthenticationPhoneNumber`, `checkAuthenticationCode`, `checkAuthenticationPassword`, `getMe`, `sendChatAction` with `chatActionTyping`, and `sendMessage`. TDLib updates are dispatched by `td::move_tl_object_as<td_api::...>` before publication. The pinned TDLib source (`conan/recipes/tdlib`, built as `Td::TdStatic`) is read for its API and its `td_api` schema; its example clients are deliberately not copied as a production architecture: raw callback wiring is replaced by typed bus events, and only `channel_tg/src/td_client.cpp` includes `td/telegram/Client.h`.

For later Telegram management, use the pinned TDLib release's generated function names and verify them at build time; the reviewed operations are contact import/delete, block-list updates, new basic/supergroup creation, member status updates, pin/delete/edit/forward, upload/download, profile photo/settings, public-chat search, and chat-message search. Each call is isolated behind a Channel management command and remains subject to TDLib flood-wait handling.

### SQLite schema

The MVP database lives at `db_data/memory.sqlite3` and uses migrations with `PRAGMA user_version`.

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

### LLM response schema

The `/v1/chat/completions` request asks for this JSON Schema and sets `temperature=0.7`, `top_p=0.9`, and `max_tokens=1024`:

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

### Context budget

The default 8,192-token context is allocated as follows: system/personality 1,200; current message 800; semantic memory and facts 2,200; recent conversation 2,000; task instructions 700; generation reserve 1,100. Whole-message truncation preserves the current message and system contract. The builder records the selected message ids and whether truncation occurred.

## Repo Structure (accepted baseline)

The repository keeps the `app/` + `lib/<layer>/<module>/` layout. The per-file map is [ARCHITECTURE § Directory Structure](ARCHITECTURE.md#directory-structure); this is the shape:

```text
smlq_sfw/
├── CMakeLists.txt                 # root project, C++23, dependencies, subdirectories, the domain-graph check
├── CMakePresets.json              # clang-22-libcxx-debug, gcc-15-*, msvc-debug/release
├── Makefile                       # the public targets (quick, gate, test, lint, lock, coverage, smoke, …)
├── scripts/                       # Python 3 standard-library helpers behind the Makefile's multi-step targets
│   └── gen_domain_rules.py                   # the rows behind docs/DOMAIN_RULES.md; --check is make rules-check
├── cmake/
│   ├── aw_smlq_sfw__add_domain.cmake          # the facade a domain's CMakeLists.txt reaches for
│   ├── aw_smlq_sfw__warn.cmake                # warning flags for one first-party target
│   ├── aw_smlq_sfw__platform_sources.cmake    # the host's twin of each PLATFORM_SOURCES primitive
│   ├── aw_smlq_sfw__domain_tests.cmake        # the Catch2 test binary behind BUILD_TESTING
│   ├── aw_smlq_sfw__check_domain_graph.cmake  # the layered-graph guard, run last by the root CMakeLists.txt
│   ├── aw_smlq_sfw__build_info.cmake          # writes smlq_sfw/build_info.hpp on every build
│   └── build_info.hpp.in
├── app/
│   ├── CMakeLists.txt             # smlq_sfw_app, executable, app tests
│   ├── main.cpp                   # the whole executable: return app::run(argc, argv)
│   ├── include/app/               # app.hpp, runtime.hpp, cli.hpp, config_loader.hpp
│   ├── src/                       # app.cpp, runtime.cpp (composition root), cli.cpp, config_loader.cpp
│   └── tests/
├── lib/
│   ├── core/                      # contracts: events, channel, llm, storage, telemetry, config, error, types
│   ├── shared/                    # platform (OS trios), qr (QR Code encoder) — link nothing smlq_sfw::
│   ├── infra/                     # telemetry, net, storage, llm — implementations behind a core interface
│   └── domains/                   # channel_tg, brain — event-bus participants, never linked to each other
├── conan/                         # conanfile.py, conan.lock, profiles/, recipes/tdlib
├── docker/                        # CI and production image definitions
├── docs/                          # architecture and MVP phase docs
├── data/                          # runtime TDLib/session, models, user media (ignored)
└── db_data/                       # runtime SQLite data (ignored)
```

### Structure rules

- `app/` owns composition, process lifecycle, signal handling, and the executable. It may link domain libraries but domain code must not depend on `app/`.
- `lib/<layer>/<module>/` is the unit of business code and its tests. Each module is registered through `cmake/aw_smlq_sfw__add_domain.cmake`, which creates a static target and a namespaced alias such as `smlq_sfw::brain`; `DEPS` are public links, `PRIVATE_DEPS` private ones. The folder is the layer and the layer is the dependency rule.
- `lib/<module>/include/<module>/` contains the public boundary for that module. Private implementation details stay under `src/` and are not included from `app/` or another domain.
- `cmake/` contains only reusable project build helpers; feature logic does not go there.
- `conan/` is the source of truth for third-party dependency versions and compiler profiles. CMake target wiring remains in the root and module `CMakeLists.txt` files.
- `docker/` contains image definitions and CI runtime support. Runtime state is mounted from `data/` and `db_data/`, never committed.

Feature ownership maps onto the layout: a channel such as Telegram or a future Discord is a `lib/domains/` module, orchestration and prompt logic is `lib/domains/brain`, SQLite/search is `lib/infra/storage`, the LLM/ComfyUI/TTS/web adapters are `lib/infra/llm` and `lib/infra/net`, and events, configuration and observability are the contracts in `lib/core/` plus `lib/infra/telemetry`. The folder is the layer and the layer is the dependency rule ([ARCHITECTURE § Domain Boundaries](ARCHITECTURE.md#domain-boundaries)); these are additions under `lib/`, not a replacement of `app/` and `lib/`.

The current root target is `smlq_sfw`; the application library is `smlq_sfw_app`; domain aliases use the `smlq_sfw::<module>` namespace. New documentation and implementation plans must use these actual target names and preserve this `app/` + `lib/<layer>/<module>/` layout.

## Tech Stack and existing tooling

| Component | Decision / current state |
|---|---|
| Language | C++23 |
| Build | CMake 4.3 presets, Conan 2, Ninja |
| Toolchains | Clang 22 with libc++ and libstdc++, GCC 15, and MSVC presets already present |
| Telegram API | TDLib userbot |
| Async | C++23 coroutines via `aw::tpl` |
| Event Bus | `aw::tobus::InProcessBus` for all MVP phases |
| LLM | Qwen3-VL-8B via llama.cpp, GGUF, port 6969 |
| Photos | ComfyUI, Flux 2 Klein, SDXL |
| Memory | SQLite by default |
| Vector search | llama.cpp embeddings with application-side cosine similarity |
| Dependencies already in Conan | `fmt/12.1.0`, `spdlog/1.17.0`, `catch2/3.16.1`, `nlohmann_json/3.12.0` |
| Quality tooling already present | `.clang-format`, `.clang-tidy`, shared PR build/lint/test/coverage workflows |

The remaining infrastructure integration is `tpl` + `tobus` + TDLib, followed by the agreed dev/prod Docker workflow. Clang 18 is not a project requirement; Clang 22 is the active LLVM toolchain.

## Key Principles

1. Events cross module boundaries; direct Channel-to-Brain calls are prohibited.
2. Brain is the only decision maker; Channels and service adapters execute typed requests.
3. `InProcessBus` is the MVP transport and `aw::tpl` is the coroutine/scheduling library.
4. External services are separate processes accessed through bounded HTTP adapters.
5. Telegram session and user data are secrets and persist under mounted data volumes.
6. Events and interfaces remain stable when a later transport split is approved.
7. `smlq_sfw` is the model trigger word and all embeddings use llama.cpp.

## Data and runtime paths

| Path | Purpose |
|---|---|
| `data/tdlib_db/` | TDLib session and Telegram cache |
| `data/user/` | downloaded/generated media |
| `data/models/` | pinned GGUF generation and embedding models |
| `db_data/memory.sqlite3` | conversation, facts, embeddings, cursors |
| `ComfyUI-Shared/workflows/` | versioned ComfyUI JSON workflows |

The repository's current checkout already contains bootstrap output from an earlier initialization. This documentation task records the reviewed target design only; it does not run the generator or overwrite that output.
