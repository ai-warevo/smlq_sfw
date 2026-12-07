# smlq_sfw Architecture

## Overview

Modular C++23 Telegram bot with TDLib — clean domain boundaries, Event Bus (aw::tobus), and observability first.

**Alpha 1 scope** (delivered): auth and the private-chat receive path; its echo reply is retired from production and kept as a test fixture

**Alpha 2 scope** (delivered): LLM replies through Gemma 3 12B IT abliterated served by llama.cpp — the flow is § Event Flow, the request and its acceptance are its LLM reply contract

**Future**: Discord, memory (SQLite → pgvector), TTS, image generation

---

## Directory Structure

```
smlq_sfw/
├── app/                          # Executable entry point and composition root
│   ├── main.cpp                  # return app::run(std::span<char*>{argv, argc}) — the whole executable
│   ├── include/app/
│   │   ├── app.hpp               # int run(std::span<char*> argv) — the CLI bootstrap, nothing else
│   │   ├── runtime.hpp           # run_configured / run_with_signals, StopSource, ChannelFactory, exit codes
│   │   ├── cli.hpp               # --version / --help text, detected before logger and config
│   │   └── config_loader.hpp     # load_config(argv): --config > SMLQ_CONFIG_PATH > ./config.json, then validate
│   ├── src/
│   │   ├── app.cpp               # run(): cli_text → Logger::Init → load_config → Logger::OpenFile → run_with_signals → exit code
│   │   ├── runtime.cpp           # the composition root: bus, channel factory, brain factory, shutdown order
│   │   ├── cli.cpp               # version_text / help_text / cli_text (fmt::print output, exit 0)
│   │   └── config_loader.cpp     # path policy + the one env read (SMLQ_CONFIG_PATH via platform::get_env) + core::validate_config
│   └── tests/
│       ├── app_test.cpp          # drives run(), run_configured() and run_with_signals() through the seams
│       ├── cli_test.cpp          # --version / --help exit 0 with the baked build metadata
│       ├── config_loader_test.cpp
│       ├── test_env.hpp          # set_env / unset_env for each host; test support only
│       └── tdlib_leak_probe.cpp  # Compile-time guard: TDLib headers stay private to channel_tg
│
├── lib/core/                        # contracts: interfaces, events, types, config, errors — links nothing smlq_sfw::
│   └── core/                        # smlq_sfw::core — domain contracts
│   │   ├── include/core/
│   │   │   ├── channel/
│   │   │   │   ├── ichannel.hpp      # IChannel interface (lifecycle only: start / stop / stop_accepting)
│   │   │   │   └── message.hpp       # IncomingMessage, OutgoingMessage, Attachment (MediaKind)
│   │   │   ├── events/               # the bus vocabulary, split by kind (events and commands only)
│   │   │   │   ├── envelope.hpp      # Envelope + HasTraceFirst<T>: every message starts with trace_id
│   │   │   │   ├── channel.hpp       # events a channel publishes: MessageReceivedEvent, ChannelErrorEvent, ChannelStoppedEvent
│   │   │   │   └── messaging.hpp     # commands a channel executes: SendMessageCommand, SendTypingCommand
│   │   │   ├── llm/
│   │   │   │   └── illm_client.hpp   # ILLMClient::generate — a query, never a bus message; GenerateRequest/Response, ActionKind
│   │   │   ├── config.hpp            # Config, TelegramConfig (proxy share link -> ProxyConfig), LlmConfig, LoggingConfig; only what the phase reads
│   │   │   ├── error.hpp             # ErrorCode enum, Error struct, std::expected
│   │   │   ├── types.hpp             # UserId, ChatId, MessageId, TraceId — aliases of int64_t / string, named for the reader
│   │   │   └── trace_id.hpp          # The trace-id sources (random for production, sequential for tests) and is_trace_id, the format oracle
│   │   └── tests/
│   │       ├── config_test.cpp        # parse_config / validate_config, the defaults, config.json.example as the template
│   │       ├── core_test.cpp         # error-code names, enum discriminators, the HasTraceFirst concept
│   │       └── test_trace_id.cpp     # The trace-id format oracle; the random source under eight threads: unique, well-formed
│
├── lib/shared/                      # leaf utilities — link nothing smlq_sfw::, so any layer may use them
│   ├── platform/                    # smlq_sfw::platform — OS primitives, one trio per feature
│   │   ├── include/platform/
│   │   │   ├── signal.hpp            # ScopedSignalHandlers (SIGINT/SIGTERM), reset_signal_handlers_to_default
│   │   │   ├── console_utf8.hpp      # enable_utf8_console
│   │   │   ├── process.hpp           # run_command (argument vector, PATH lookup, never a shell)
│   │   │   ├── console_line.hpp      # read_console_line (stop-aware line from stdin)
│   │   │   ├── private_dir.hpp       # ensure_private_directory (session directory, owner-only on POSIX)
│   │   │   ├── env.hpp               # get_env / set_env / unset_env (the only environment access)
│   │   │   ├── fd_stream.hpp         # CaptureStream (a C stream redirected into a file for a scope)
│   │   │   └── terminal_echo.hpp     # ScopedEchoOff
│   │   ├── src/
│   │   │   ├── posix/<name>.cpp      # the half this host compiles
│   │   │   └── win32/<name>.cpp      # the other half; a fail-closed stub where it has never run on the real OS
│   │   └── tests/
│   │       ├── platform_test.cpp     # On every host
│   │       └── posix_test.cpp        # Only where the POSIX half is compiled
│
│   └── qr/                          # smlq_sfw::qr — QR Code encoder, a leaf any domain may link
│   │   ├── include/qr/qr_code.hpp    # encode_qr (byte mode, level M, v1-10), render_qr (Unicode half blocks)
│   │   ├── src/qr_code.cpp           # Reed-Solomon, masking, zigzag placement; verified against the reference encoder
│   │   └── tests/qr_test.cpp         # version selection, fixed patterns, determinism, render shape
│
├── lib/infra/                       # implementations behind a core interface, never on the bus — link core, shared, infra
│   ├── telemetry/                   # smlq_sfw::telemetry — logging, metrics, tracing
│   │   ├── include/telemetry/
│   │   │   └── logger.hpp            # Logger (spdlog, formatted with fmt) + Trace/Debug/Info/Warn/Error/Critical
│   │   ├── src/
│   │   │   └── logger.cpp            # Init/Shutdown/OpenFile: console sink, then the rotating file sink from config
│   │   └── tests/
│   │       └── telemetry_test.cpp    # Logger initialization and level filtering
│   └── llm/                          # smlq_sfw::infra::llm — the llama.cpp adapter behind core::llm::ILLMClient
│       ├── include/llm/
│       │   ├── http_transport.hpp    # IHttpTransport: one blocking POST; make_curl_transport (libcurl)
│       │   ├── http_worker.hpp       # HttpWorker: the threads a blocking call runs on, resuming the coroutine on the pool
│       │   └── llama_client.hpp      # LlamaClient (retry, validation), LlamaClientOptions, make_chat_completion_body
│       ├── src/
│       │   ├── http_transport.cpp    # libcurl easy handle per call; NOSIGNAL; deadline -> llm_timeout
│       │   ├── llama_client.cpp      # the retry loop: connect/408/429/5xx, 250 ms then 1 s; never a timeout or a 4xx
│       │   ├── llama_request.cpp     # /v1/chat/completions body with the reply JSON Schema
│       │   └── response_validator.cpp # envelope -> GenerateResponse; finish_reason "length" is a cut reply
│       └── tests/
│           └── llm_test.cpp          # scripted transport: request shape, every retry path, every malformed shape, the cap
│
└── lib/domains/                     # event-bus participants, isolated from one another — link core, shared, infra, never domains
│   ├── channel_tg/                  # smlq_sfw::channel_tg — TDLib integration
│   │   ├── include/channel_tg/
│   │   │   └── tg_channel.hpp        # create_channel — the only public header, and it is TDLib-free
│   │   ├── src/                      # private: TDLib types stop here
│   │   │   ├── td_client.hpp         # ITdClient seam: send(request_id, function), receive(timeout)
│   │   │   ├── td_client.cpp         # td::ClientManager behind ITdClient — the only TU including td/telegram/Client.h
│   │   │   ├── tg_channel_factory.hpp # Injected environment (QR renderer, console input, client, clock) + make_channel
│   │   │   ├── tg_channel_impl.hpp    # class TgChannel declared once — private to src/, named nowhere else, reached only through make_channel
│   │   │   ├── token_bucket.hpp/.cpp # Classic token bucket on an injected clock; the arithmetic every RATE bucket stands on
│   │   │   ├── outbound_text.hpp/.cpp # Telegram's 4096-unit limit and the code-point-safe split
│   │   │   ├── outbound_policy.hpp/.cpp # validate_outbound: empty text, attachments, authorization — decides, never logs
│   │   │   ├── request_tracker.hpp/.cpp # RequestKind's tables and the bounded request table: registered before send, taken before apply
│   │   │   ├── inflight_sends.hpp    # Provisional sendMessage answers holding their trace until the outcome update
│   │   │   ├── outbound_limiter.hpp/.cpp # The outbound gate: flood pause, per-chat quota, process-wide ceiling — on one lock, never logging
│   │   │   ├── sender_limiter.hpp/.cpp # The inbound per-sender buckets and the husband/contact tier selection — never logging
│   │   │   ├── roster.hpp/.cpp     # What TDLib said about who is who: chat and sender kinds, the allowlist with the husband pinned, own id — never logging
│   │   │   ├── seen_messages.hpp    # The dedup cache: the last 128 (chat, message) pairs for ten minutes on the injected clock
│   │   │   ├── inbound_policy.hpp/.cpp # decide(): the first failing inbound check as a DropReason, over facts the channel gathers — never logging
│   │   │   ├── prompt_thread.hpp/.cpp # The prompt thread: one pending prompt, the wake-up, the stop token, the join — every decision stays with the channel's seam
│   │   │   ├── tg_channel.cpp        # TgChannel's lifecycle and receive loop: start/stop, open(), the bounded shutdown steps, the marks, the factories
│   │   │   ├── tg_channel_auth.cpp   # TgChannel's login: the update dispatcher, the authorization states, the prompts, proxy and session parameters
│   │   │   └── tg_channel_traffic.cpp # TgChannel's traffic: the send path, the answers to requests, the inbound message from the filter to the bus
│   │   └── tests/
│   │       ├── testing.hpp           # FakeTdClient, FakeClock, make_test_channel — test support, never public
│   │       ├── channel_fixture.hpp  # The shared Fixture that drives a started channel through the fake client — test support, never public
│   │       ├── test_inbound_filter.cpp  # The access and kind rules the filter applies — every case tagged with its RULE-* IDs
│   │       ├── test_inbound_publish.cpp # What an accepted message becomes: the event, its trace id, the read receipt, the counters
│   │       ├── test_auth.cpp           # The login: authorization states, QR, phone, setTdlibParameters, the session key
│   │       ├── test_auth_prompt.cpp   # The prompt thread: asking, retrying, failing closed, stopping mid-prompt
│   │       ├── test_outbound.cpp        # What the channel sends: sendMessage, the 4096 split, refusals, outcomes
│   │       ├── test_outbound_policy.cpp # The pure units on their own: validate_outbound's order, TokenBucket's arithmetic, the cut
│   │       ├── test_request_tracker.cpp # The bookkeeping on its own: the 1,024 bound, take-once, RequestKind's tables, the inflight trace
│   │       ├── test_ratelimit.cpp       # Every bucket: per sender, per chat, process-wide, the 429 pause
│   │       ├── test_limiters.cpp       # The limiters on their own: gate order, the 429 pause, chat and ceiling buckets, tiers, the 1,024-row chat map
│   │       ├── test_roster.cpp         # The roster and the dedup cache on their own: the husband pinned, default deny, the rebuild, the kinds, the TTL and the bound
│   │       ├── test_inbound_policy.cpp # The inbound decision on its own: the twelve drop reasons in the filter's fixed order, the strict backlog boundary
│   │       ├── test_lifecycle.cpp       # start/stop races, the ordered shutdown, its bounded steps, terminal events, the receive boundary
│   │       ├── test_connection.cpp     # The connect windows and the proxy setup
│   │       └── posix_test.cpp        # Only where the POSIX half is compiled: the session directory is owner-only
│
│   └── brain/                       # smlq_sfw::brain — business logic orchestrator
│       ├── include/brain/
│       │   ├── handler.hpp           # Handler<T> (a feature's reaction to one message) + HandlerRunner<T>
│       │   ├── orchestrator.hpp      # Orchestrator: owns the handlers and one ordered stop(); create_orchestrator
│       │   └── echo_delay.hpp        # EchoDelayPolicy, NaturalEchoDelay, sleep_fn
│       ├── src/
│       │   ├── echo_handler.{hpp,cpp} # Alpha 1's rule: typing + natural delay + "Echo: " reply — the tests' fixture since Alpha 2, added by no production factory
│       │   ├── llm_handler.{hpp,cpp}  # Alpha 2's rule: typing, the presence pause, ILLMClient::generate, the reply or the fallback, the llm_* metrics
│       │   └── orchestrator.cpp      # the registry: start()/stop() over the runner set; the production factory (LlmHandler only)
│       └── tests/
│           ├── testing.hpp           # FixedDelay, RecordingSleep, FakeClock, make_echo_orchestrator
│           ├── brain_test.cpp        # the production graph with the model replaced by a fixed reply; create_orchestrator's wiring
│           ├── test_echo.cpp         # the rule, the processing-time observation, 1000-message contention
│           ├── test_llm.cpp          # the reply path: trace and reply_to after typing, the prompt, the pause, the fallback
│           └── test_orchestrator.cpp # the runner: delivery, cancellation, the stop() order, per-chat order
```

---

## Module Dependencies

The table mirrors the `DEPS` / `PRIVATE_DEPS` lists of every [CMakeLists.txt](../lib/core/CMakeLists.txt) one to one; `cmake/aw_smlq_sfw__add_domain.cmake` turns `DEPS` into public links (their headers reach every consumer of the domain) and `PRIVATE_DEPS` into private ones (the include path stops at the domain's own `src/` and `tests/`).

| Layer | Target | Public `DEPS` | `PRIVATE_DEPS` |
|---|---|---|---|
| `core` | `core` | `aw::aw_tpl`, `nlohmann_json`, `fmt`, `ctre` | — |
| `shared` | `platform` | — | — |
| `shared` | `qr` | `fmt` | — |
| `infra` | `telemetry` | `core`, `spdlog`, `fmt`, `prometheus-cpp::pull` | `platform` |
| `infra` | `llm` | `core`, `aw::aw_tpl`, `nlohmann_json`, `fmt` | `telemetry`, `CURL::libcurl` |
| `domains` | `channel_tg` | `core`, `aw::aw_tpl`, `aw::aw_tobus`, `fmt`, `ctre` | `qr`, `telemetry`, `platform`, `Td::TdStatic` |
| `domains` | `brain` | `core`, `aw::aw_tobus`, `aw::aw_tpl`, `fmt` | `telemetry` |
| — | `app` | `core`, `telemetry`, `channel_tg`, `brain`, `llm`, `fmt`, `aw::aw_tpl`, `aw::aw_tobus` | `platform` |

Every row satisfies the layer rule by inspection: a `shared/` module links no `smlq_sfw::` target, an `infra/` one only `core`/`shared`/`infra`, a `domains/` one only `core`/`shared`/`infra`. The third-party columns are outside the rule, as before.

Module-to-module edges only (infrastructure omitted). The folder under `lib/` is the layer, and the layer is the rule — a module may link only its own layer or one above it:

```
core     → nothing smlq_sfw::
shared   → nothing smlq_sfw::
infra    → core, shared, infra
domains  → core, shared, infra      never domains: siblings talk through IEventBus on events declared in core
```

The edges as they exist today:

```
app ─────────> channel_tg, brain, telemetry, core, platform   composition root: may link every domain
channel_tg ──> core, telemetry, platform, qr                 telemetry for telemetry/logger.hpp only; qr for the login QR
brain ───────> core, telemetry                               telemetry for telemetry/logger.hpp only
telemetry ───> core, platform                                implements core::ITelemetry
platform ────> nothing                                       links no domain and no library
qr ───────────> nothing (fmt only)                             a leaf: any layer may link it, it links none
core ─────────> no domain, no aw::tobus
```

`aw_smlq_sfw__check_domain_graph()` ([cmake/aw_smlq_sfw__check_domain_graph.cmake](../cmake/aw_smlq_sfw__check_domain_graph.cmake), called at the end of the root `CMakeLists.txt`) reads each module's layer from its directory and fails the configure on any edge outside the rule — a one-way `domains/brain → domains/channel_tg` or a `shared/qr → core` is caught, not only cycles. The guard is one of four single-responsibility files the facade [cmake/aw_smlq_sfw__add_domain.cmake](../cmake/aw_smlq_sfw__add_domain.cmake) includes — warning flags, platform-twin selection, test registration and the graph guard — so a domain's `CMakeLists.txt` reaches one entry point while each rule stays reviewable on its own.

No circular dependencies; `core` defines contracts, the other domains implement or consume them. `telemetry` in `channel_tg` / `brain` is private: only the domains' `.cpp` files include it, so their headers stop at the domain. `aw_smlq_sfw__check_domain_graph()` (end of the root `CMakeLists.txt`) enforces this shape at configure time: it fails on a cycle between domains and on any `smlq_sfw::` link in `core`, because CMake itself links cyclic static libraries without complaint. The one `smlq_sfw::` target outside `lib/` — `smlq_sfw::build_info`, the root's generated build-metadata header — is not a registered domain, so the check passes over it as it does over a third-party target.

---

## Event Flow

1. **TgChannel** receives TDLib update → filters (private chat by `updateNewChat`, regular sender by `updateUser` — never the id's sign, `RULE-CHAT-03/04`; husband + contacts, text, startup backlog, dedupe — every one of them a `RULE-*` entry in [DOMAIN_RULES.md](DOMAIN_RULES.md), the binding catalog). The backlog boundary is cut in **Telegram's seconds** when the session becomes ready — the `unix_time` option TDLib reports — and a `date_` before it is dropped; no host clock takes part, so clock skew on the host drops nothing live and answers no backlog, and a message dated in the start-up second passes (strict `<`)
2. **TgChannel** publishes `MessageReceivedEvent{trace_id, message: IncomingMessage{chat_id, message_id, sender_user_id, received_at, text}}` to `aw::tobus::InProcessBus`; `received_at` is the message's TDLib `date` (UTC) and `sender_user_id` is always a regular user, because the filter in step 1 has already dropped everything else — so the message carries no `is_self` / `is_private_chat` flag and no attachment list: a published message is from a person in a private chat, not self-sent and text-only by construction, and the phase that lifts a rule adds the field with its producer
3. **Brain::Orchestrator** subscribes to events → `brain::LlmHandler`, the one handler `create_orchestrator` adds (Alpha 1's `EchoHandler` stays in the tree as the tests' fixture and is added by no production factory):
   - Log received message, publish `SendTypingCommand{trace_id, chat_id}`
   - Sleep 1.5–3s (random) — the Alpha 1 presence pause, `EchoDelayPolicy`'s decision, kept before the model is asked
   - `co_await ILLMClient::generate(...)` — a query on `core::llm::ILLMClient`, answered by `infra::llm::LlamaClient`; the request and the response never ride the bus
   - Publish `SendMessageCommand{trace_id, chat_id, text = reply}` under the same `trace_id`; a generation that fails after its retries publishes the fixed fallback text instead, so a question is never left unanswered
4. **TgChannel** subscribes to `SendMessageCommand` and `SendTypingCommand` in `start()` and turns them into TDLib `sendMessage` / `sendChatAction`; a command with empty text or with attachments is rejected whole with an `Error` line (`channel_send_fail`), and a text over Telegram's 4096-character limit is sent as consecutive messages cut on a character boundary, the first of them the reply; every request is tracked by query id with its kind, chat and `trace_id`, so a response is dispatched by what was asked (never by the result's type) and `updateMessageSendSucceeded` / `updateMessageSendFailed` are logged under the trace the message was sent with; `IChannel` is lifecycle-only (`start` / `stop`), so the composition root holds no channel pointer it could call
5. **TgChannel** publishes `ChannelErrorEvent` when it cannot recover; **app** subscribes, sets exit code 2 and stops the process

**How a failure is reported (the error contract).** A function that can fail returns `std::expected<T, core::Error>` (`core/error.hpp`); `core::Error` is `{code, message, trace_id}` — a stable `core::ErrorCode` a caller can branch on, the message a log shows, and the `TraceId` the failure belongs to — and is logged at `Error` or above before it is returned. A command on the bus has no caller to return to, so the channel answers the same way in its log: every outbound refusal is one line with `trace_id`, `chat_id` and `error_code=<n> (<name>)`, counted in `tg_messages_sent_total{status="dropped"}` where a message is what was dropped. The code is the reason: `channel_auth_fail` for a command to a channel not yet authorised (not retried — the publisher is gone by the time the session is ready), `channel_send_fail` for a command rejected as unsendable (empty text, attachments, TDLib's refusal) and for a request issued before the client exists (a programming error), `channel_rate_limit` for a limiter drop (a `Warn`: recoverable by design, the token comes back) and for TDLib's 429. Terminal failures (logout, TDLib closed, credentials rejected) are the other half of the same contract: `ChannelErrorEvent{trace_id, code, message}`, consumed by the composition root.

**The LLM reply contract.** `infra::llm::LlamaClient` POSTs `make_chat_completion_body(...)` to `<llm.endpoint>/v1/chat/completions`: the configured `model`, the messages in order (`system` = `llm.system_prompt`, then `user` = the text — nothing else, the recent-context window is Beta 1's), `temperature 0.7`, `top_p 0.9`, `max_tokens 1024`, and `response_format` = the schema below, so the server constrains decoding to it and the client never looks for JSON inside prose. The server's context is 8,192 tokens ([DEPLOYMENT](DEPLOYMENT.md#starting-the-bot-with-a-model-server)) and the system prompt is budgeted at 1,200 of them ([CONFIGURATION](CONFIGURATION.md#keys)). The accepted object is exactly `{reply, actions}`: `reply` is 1–4096 UTF-8 characters, `actions` at most four of `{kind: none | image | voice, prompt? ≤ 512}`; additional properties are rejected and anything outside the object is invalid.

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

Deadlines and retries: a 2 s connect and a 45 s total deadline per attempt, and at most two retries — after 250 ms, then 1 s — only for a connect failure (reset, refused, DNS), an HTTP 408, 429 or 5xx. A timeout is never retried (a second 45-second wait is a worse answer than the first) and neither is any other 4xx (a request this client will keep getting wrong). Every failure is one stable `core::ErrorCode`, logged at `Error` with its trace before it is returned: `llm_unavailable` (300: the transport failed, 408, 5xx), `llm_timeout` (301: a deadline), `llm_rate_limited` (303: 429) and `llm_invalid_response` (302: any other non-2xx status; a reply cut by `max_tokens`, which llama.cpp answers with `200` and `finish_reason == "length"`; a non-object, a missing or extra key, an empty or overlong reply, a malformed action). The process-wide cap is two concurrent requests — `HttpWorker`'s thread count, so a third call waits its turn — and per-chat order is `HandlerRunner`'s, as for every handler. The logs carry the trace, the HTTP status or error code, the attempt, the prompt and completion token counts and the action count (`llm: completion ok` at Debug, `llm: rejecting completion` / `HTTP <status>` / `transport failed` at Error, `transient failure … retrying` at Warn, `brain: llm reply` at Info); the message names what was wrong, never the content. `image` and `voice` actions are counted and logged, not executed, until RC 1. Every call is also one `llm_requests_total{status}` increment and one `llm_generation_latency_seconds` observation, reported by `LlmHandler` with the same code the log carries ([§ Observability](#observability)); `ILLMClient::embed` is [Beta 1's](../todo/mvp_beta1.md). `lib/infra/llm/tests/llm_test.cpp` pins the request field by field against this schema and every retry and rejection path through a scripted transport; the WireMock double ([DEPLOYMENT](DEPLOYMENT.md#test-double-for-http-services)) speaks the same protocol over a real socket, for a run against a server.

Every arrow between domains in this flow is a bus event; `app` wires lifecycles and owns the exit code only.

---

## Domain Boundaries

Every domain is a static library that talks to the others through two seams only: the contracts in `core` and `aw::tobus::IEventBus`.

**Allowed edges in `lib/` — the layer rule.** The folder is the layer, and the layer is the rule: `core/` links nothing `smlq_sfw::`; `shared/` (`platform` the OS primitives, `qr` the encoder) links nothing `smlq_sfw::`, so any layer may use it; `infra/` (`telemetry`, `llm`) links `core`, `shared`, `infra`; `domains/` (`channel_tg`, `brain`) links `core`, `shared`, `infra` and **never another `domains/` module**. A `shared/` module knows no domain's vocabulary — the QR encoder's banner, instructions and output stream belong to the caller — so a dependency-free capability goes there, never into `core`, which is contracts only.
- `aw::aw_tobus` — as `std::shared_ptr<aw::tobus::IEventBus>`; a domain never names `InProcessBus`. Only `app/src/runtime.cpp` constructs the transport, so swapping in a network transport later is a one-file change.
- `telemetry/logger.hpp` — the logging functions are a sanctioned direct include in every domain. Diagnostics never travel on the bus.
- Infrastructure: `aw::aw_tpl`, `fmt`, `ctre`, and per-domain libraries such as `Td::TdStatic` in `channel_tg`.

Any `smlq_sfw::` link outside the layer rule is a defect, and `aw_smlq_sfw__check_domain_graph()` fails the configure on it. `telemetry/logger.hpp` is the one `infra` header every layer includes directly: diagnostics never ride the bus. `core` links no domain and no bus; `app` is the composition root and the only component that decides the process exit code.

**Adding an interaction:** declare the struct in `lib/core/include/core/events/<kind>.hpp` — `channel.hpp` for a fact a channel publishes, `messaging.hpp` for an order a channel executes, a new `<context>.hpp` for a new area — starting with `TraceId` (the `static_assert(events::HasTraceFirst<T>)` in those files is the check; every trace id value comes from a source in `core/trace_id.hpp`, never from a hand-built string), the id aliases from `core/types.hpp`, then `publish<T>(...)` from the producer and `subscribe<T>(...)` in the consumer's `start()`, keeping the returned `aw::tobus::Subscription` as a member that the consumer's `stop()` cancels. Never add a method to another domain's interface for a notification. A struct whose name ends in `Request` or `Response` is a method's parameter or return value, not a bus message: a caller that needs the answer is a query (next paragraph), and a one-way bus has no way to hand it back.

**When not to use the bus:** a query that needs a result (store and load memory, generate a completion) stays a coroutine method on a `core` interface that the implementing domain provides; a metric or health observation goes through the injected `core::ITelemetry`. `publish` is fire-and-forget and never returns a value; routing counters through the pool would queue them under load and make `drain()` wait on a counter.

**Semantics that shape the code:**

- `publish` returns before any handler runs: handlers execute concurrently on the `aw::tpl` pool, with no ordering between handlers or between two events delivered to one handler — workers race for the subscriber's mutex, so a burst arrives in any order. Ordering per chat is the consumer's concern, and the order a consumer can keep is one the message carries: Brain's `HandlerRunner` queues a handler's messages per chat sorted by `message_id` (Telegram's sequence, which the channel publishes in), and its drain loop first `co_await`s the bus's `drain()` — the quiescence point that says every delivery started before it has run its (enqueue-only) callback — before taking the lowest id. Without that barrier a loop spawned by the burst's last message would take it at once. The runner also bounds the work: `HandlerLimits{max_inflight, max_queue_per_chat}`, overflow dropped at `Warn` with the message's `trace_id`.
- Cancelling a `Subscription` stops new deliveries only; a delivery already spawned runs to completion. A consumer that tears down state a handler reads therefore cancels its subscriptions and then `co_await bus_->drain()` before touching it — Brain's `stop()` does exactly that — or is stopped by the composition root after the root's own drain, which is the channel's contract: `IChannel::stop()` assumes no command delivery is in flight and never drains a bus it does not own.
- `drain()` is the quiescence point and is idempotent; the composition root is the component that knows when every publisher has stopped, so the shutdown order is its sequence in [runtime.cpp](../app/src/runtime.cpp): `channel->stop_accepting()` (no new `MessageReceivedEvent`) → `brain->stop()` (joins every handler) → `bus->drain()` (the handlers' last commands reach the channel) → `channel->stop()`. The last step is the receive loop's, on its own thread: settle the sends still pending, send TDLib's `close`, keep receiving until `authorizationStateClosed`, each within `kShutdownStepTimeout` on the injected clock, and only then destroy the client — a step that runs out of time logs at `Error` and the shutdown goes on. Destroying a client TDLib has not confirmed makes `~ClientManager` close it in a loop with no bound, which is why the close is explicit and logged.
- `TgChannel`'s `start()` / `stop_accepting()` / `stop()` follow its `Lifecycle` state machine (`idle → starting → running → quiescing → stopping → stopped`, guarded by `lifecycle_mutex_`): repeated calls are logged no-ops, `stop()` waits for a `start()` still in flight so no thread outlives it, and a stopped channel is not restartable (TDLib needs a fresh client) — build a new one. `stop_accepting()` is the composition root's first shutdown step (inbound traffic ends, commands go on, terminal failures are no longer reported); `stop()` is its last, after the root drained the bus — the channel never drains itself. Never hold `lifecycle_mutex_` across a `co_await`.
- **The console is never read from the receive thread.** `WaitCode` / `WaitPassword` only call `TgChannel::request_prompt()` (`src/tg_channel_auth.cpp`), which hands the request — and a seam, a `std::function` deciding what a value sends and what a missing one means — to `PromptThread` (`src/prompt_thread.hpp`); that one thread calls the injected `auth_input_fn` (console provider in production, fake in tests), runs the seam off the receive thread, and zeroes its copy of the answer once the seam returns. A provider receives the thread's `std::stop_token` and must return promptly once stop is requested — `stop()` joins the prompt thread and is expected to stay bounded.
- A handler's exception goes to `EventBusConfig::on_error`, never to the publisher.
- A publisher's exception is the publisher's own: `publish` throws when the transport cannot carry the event (`InProcessBus`: `std::logic_error` for two event types sharing an id). The channel's receive thread is therefore its own exception boundary — an iteration that throws is logged at `Error` with `bus_publish_fail`, the request and object ids and the streak `n/telegram.receive_failure_limit`; a response handled cleanly starts the streak over, and the limit in a row is a terminal `ChannelErrorEvent` like any other. `shutdown_step()` sits outside the boundary so that a failing loop still lets `stop()` finish.

**Future network transport:** `InProcessBus` hands every subscriber a reference to the published object and never serialises, so no event needs a codec today. When a transport splits the domains across processes, specialise `aw::tobus::EventTraits<T>` next to the event in `core` (`name = "smlq_sfw.<area>.<Event>"` plus `serialize` / `deserialize`, or `JsonEventTraits<T>`), add `aw::aw_tobus` to `core`'s `DEPS` at that point, and give every event type a distinct name — `EventTypeId` is the FNV-1a hash of that name and only detects clashes within one process.

**`app/` is two things under one roof.** `app.hpp` / `app.cpp` is the CLI bootstrap: `run(argv)` answers `--version`/`--help`, initialises the process logger, loads the config and maps the outcome to the exit codes in [RUNTIME.md](RUNTIME.md#exit-codes). `runtime.hpp` / `runtime.cpp` is the host-agnostic half: `run_configured(const Config&, ChannelFactory, StopSource&)` builds the graph, runs it until the host's `StopSource` says stop (or a signal, a dead channel or a failed start does) and returns an exit code — no argv, no logger setup, no process side effect. A TUI, a GUI or a library host includes `app/runtime.hpp` and calls `run_configured` with its own `StopSource`; the bounded-signal test's `ManualStop` is the existence proof that the seam works. The composition root is `runtime.cpp`: it is the one file that links both domains, which the layer rule forbids anywhere under `lib/`.

---

## Constructor Injection and the Composition Root

A domain class never builds a collaborator. Everything it needs to touch the outside world — bus, telemetry, storage, LLM / HTTP / TDLib clients, clocks, sleepers, random sources, the filesystem — arrives through the constructor as an abstraction it owns no knowledge of, and only `app/` decides which concrete object fills each slot. A class that is wired this way is unit-tested by handing it fakes; nothing else in `lib/` has to be mocked.

**Rules**

1. **Constructor only.** Collaborators are `std::shared_ptr<Interface>` or `std::function` parameters, stored as members. No `std::make_shared` / `std::make_unique` of a service inside a domain class, no member of a concrete IO type (`std::thread`, `prometheus::Registry`, `td::ClientManager`, a socket, a file stream), no default argument that constructs a collaborator (`telemetry = std::make_shared<core::ITelemetry>()` hides the decision — `app` passes it).
2. **Abstractions live where they are consumed.** A seam that another domain also implements is a `core` interface (`ITelemetry`, `IChannel`, `ILLMClient`; the phase plans under `todo/` name the ones Beta 1 adds). A seam only the owning domain swaps — QR renderer, console input, TDLib client, steady clock, sleeper, delay policy — is a `std::function` alias or a tiny interface in that domain's `src/`, next to the class that calls it; it never widens `core`'s public contract.
3. **Concrete types are created in exactly two places:** the composition root (`app/src/runtime.cpp`, `app/src/config_loader.cpp`) and a domain's own public factory that *is* the production wiring for that domain (`channel_tg::create_channel`, `brain::create_orchestrator`), which `app` calls. `make_channel(...)` in `src/tg_channel_factory.hpp` is the injected constructor; `create_channel` is the one function allowed to fill it with `make_td_client`, `print_login_qr`, `console_auth_input`, and `create_orchestrator` the one that fills the Orchestrator with `NaturalEchoDelay`, `async_sleep` and the real clock — so the composition root names neither. The production set lives in the domain because it is the only place that knows those types exist, not because the domain may decide dependencies.
**Handlers.** A feature's reaction to one bus message is a `Handler<T>` (`brain/handler.hpp`): one class, one
`handle(T message, CancellationToken)` coroutine, the business rule and nothing else. `HandlerRunner<T>` owns
everything else once for every handler — the subscription, running each delivery as a tracked task, skipping
deliveries once stopping began, routing exceptions to the log, and the ordered `stop()`: unsubscribe, drain,
cancel, join, final drain (pinned by `test_orchestrator`). `Orchestrator` holds a set of runners and one shared
cancellation source and task group, so shutdown is a single sequence; it subscribes to nothing and holds no rule.
The message is passed **by value** into `handle`: the coroutine runs after the bus's delivery frame is gone, and a
reference there read a reused frame under contention. Per-chat ordering lives in `HandlerRunner`, the one place
that spawns: a per-chat queue sorted by `message_id`, a drain loop that first awaits the bus's `drain()` so the
whole burst is queued before the lowest id is taken, and `HandlerLimits` as the process-wide and per-chat bound.
Alpha 2's reply pipeline is one such handler, `brain::LlmHandler`: it asks `ILLMClient` — a query, not a bus round trip — and publishes the reply (the request and its acceptance are the LLM reply contract in § Event Flow).

4. **No ambient state.** A domain class reads no global clock (`std::chrono::*::now()`), no global RNG (`std::random_device`, a `static std::mt19937`), no environment variable, no process singleton. `telemetry/logger.hpp` is the one sanctioned global: logging is fire-and-forget diagnostics, never a collaborator whose behaviour a test needs to observe. `telemetry::Logger` itself is a process-wide sink setup and is initialised once by `app::run()`.
5. **Factories over statics.** Where a domain needs a collaborator *later* than construction (TDLib's client must exist only after `start()`), the constructor takes a factory (`td_client_fn = std::function<std::shared_ptr<ITdClient>()>`), not a static accessor.

**Current seams**

| Domain class | Injected |
|---|---|
| `brain::EchoHandler` (via `Handler<T>`; the tests' fixture since Alpha 2) | `IEventBus`, `ITelemetry`, `EchoDelayPolicy` (`NaturalEchoDelay`, chosen by the factory), `sleep_fn` (`async_sleep`, chosen by the factory), `steady_clock_fn` |
| `brain::LlmHandler` (via `Handler<T>`) | `IEventBus`, `ITelemetry`, `ILLMClient` (`infra::llm::LlamaClient`, chosen by the composition root), `EchoDelayPolicy`, `sleep_fn`, `steady_clock_fn`, the system prompt text |
| `infra::llm::LlamaClient` | `IHttpTransport` (`CurlTransport`, chosen by the composition root), `LlamaClientOptions` (endpoint, model, deadlines, retry delays), the worker thread count |
| `brain::Orchestrator` | `IEventBus`; the handler set (`create_orchestrator` adds the production one, tests add fakes through `add_handler<T>`) |
| `channel_tg::TgChannel` (`src/tg_channel_impl.hpp`, via `make_channel`) | `IEventBus`, `ITelemetry`, `td_client_fn` (`ITdClient` factory), `qr_renderer_fn`, `auth_input_fn`, `steady_clock_fn` (rate limits, contacts back-off), `trace_id_fn` |
| `telemetry::Telemetry` | none — it *is* the `ITelemetry` implementation; `create(bind)` is its factory (prometheus types are private to `metrics.cpp`; `HealthState` reading the real clock is correct for an uptime gauge) |
| `telemetry::Logger` | none — process-wide sinks by design (`Logger::Init` / `Shutdown`) |
| `core::parse_config` / `load_config_file` | pure functions over a string / a path (`load_config_file` opens the file itself; it is called from `app` only) |

The one remaining direct environment access in a domain is `platform::ensure_private_directory(tdlib_db_path)` in `TgChannel::open()` (mode `0700`; a pre-existing directory open to others is restricted, with a `Warn`): TDLib refuses to start without the directory, the path comes from config, and the channel tests run it against a temp directory — a `mkdir_fn` seam would be one more parameter to test a one-line call. Add it only if a test ever needs to make the call fail. The session key (`telegram.tdlib_db_key`: hex in config, bytes to TDLib) is decoded in `open()` like the proxy link and never logged; a session made under another key is TDLib's 401 on `setTdlibParameters`, and the terminal message carries the migration step ([DEPLOYMENT.md § Session at rest](DEPLOYMENT.md#session-at-rest)).

`net` and `storage` do not exist yet: a `core` interface and its `infra` implementation land together, by the phase that first calls them (Beta 1), injected like the table above. `llm` landed that way with Alpha 2.

**Blocking calls never run on the pool.** `aw::tpl`'s `ThreadPool` executes the channel, the bus and every handler, and `Task::run` would put a blocking callable on one of its workers: a 45-second curl there holds a coroutine's thread hostage. `infra::llm::HttpWorker` is the pattern for any blocking I/O behind a `core` interface — the adapter owns as many threads as the concurrency cap allows, runs the call on one of them, and resumes the awaiting coroutine with `detail::schedule_on_pool`, which lands on the global pool from a foreign thread. The worker joins its threads in its destructor, so a request in flight at shutdown finishes first, bounded by the transport's own timeout.

**Testing consequence:** a domain test never needs a mocking framework. `tests/testing.hpp` of the owning domain provides the fakes (`FakeTdClient`, `FakeClock`), and a test asserts through surfaces that already exist — the bus, the recording `ITelemetry`, the fake client's sent-request log — never through a test hook on the production class ([AGENTS.md § Testing](../AGENTS.md#testing)).

---

## Observability

- **Logs**: one text record per line — timestamp, thread id, level, source location, message (`trace_id` in the message) — on the console (colored) and in the rotating file sink (`logging.file`, `logging.max_size_mb`, `logging.max_files` in config.json: appended to, never truncated; empty path = console only). No JSON formatter: nothing consumes the records structurally. Records are formatted with `fmt`, the library every built string uses, so a type carries one `fmt::formatter` for its log lines and its built strings; a log call never throws — a formatter that throws drops the record and reports it on stderr. The logger is initialised once per process by `app::run()`: `telemetry::Logger::Init("smlq_sfw")` is the console sink and the flush policy (`Warn` and above are written through before the call returns, the rest once a second), called before the config is loaded so a config error has a console; `telemetry::Logger::OpenFile(file, max_size_mb, max_files)` attaches the rotating file sink — appended to on every start, rotated into `smlq_sfw.1.log`, `.2.log`, … with `logging.max_files` kept — or leaves the logger console-only when the path is empty or the file cannot be opened (a `Warn`, never a failed start); `telemetry::Logger::Shutdown()` flushes all sinks before exit. A host that calls `run_configured()` directly makes both calls itself. Every record carries the thread id: lines from the receive thread and the pool threads interleave, and a record that cannot be attributed to a thread cannot be put back in order. Which level to use, and the secrets that never reach the log, are in [CODING_CONVENTIONS.md § Logging](CODING_CONVENTIONS.md#logging).
- **Metrics and health**: prometheus-cpp HTTP server on `metrics_bind` (config.json, default `127.0.0.1:9090`, disabled by `telemetry_enabled=false`). Domains report through `core::ITelemetry`; `telemetry::Telemetry` implements it.
  - `/metrics`: all metrics and the health gauges
  - `/health`: `tg_health_authorized`, `tg_health_connected` (1 only once TDLib reports `connectionStateReady`), `tg_health_uptime_seconds`, `tg_health_last_received_timestamp_seconds`, `tg_health_last_sent_timestamp_seconds`, `llm_health_last_ok_timestamp_seconds` (informational and outside the container check: a failed generation degrades to the fallback reply, and an unreachable model must not restart the bot); container health checks require both `tg_health_authorized 1` and `tg_health_connected 1`
  - `tg_messages_received_total{status="accepted|filtered"}`
  - `tg_messages_sent_total{status="ok|error|dropped"}`
  - `tg_message_processing_seconds` (histogram to 60 s, message received → reply published: the presence pause plus the generation)
  - `llm_requests_total{status="ok|unavailable|timeout|rate_limited|invalid_response"}` — one increment per `ILLMClient::generate` call, the client's retries included; the label is the `core::ErrorCode` the call failed with, so a series and its `Error` lines share a word
  - `llm_generation_latency_seconds` (histogram to the 45 s deadline, the generate call alone)
  - Labels are enums; never chat or user ids
  - Scraping and dashboards are not part of the process: the Compose profile `observability` adds a Prometheus that scrapes `/metrics` and a Grafana provisioned from `tools/grafana/` ([DEPLOYMENT § Observability profile](DEPLOYMENT.md#observability-profile)); it needs `metrics_bind` on `0.0.0.0`, a port no flavour publishes outside `smlq-net`
- **Tracing**: 16-char hex `trace_id` per message, carried through Event Bus

---

## Configuration

All settings, secrets included, live in one JSON file. `app::load_config(argv)` finds it — `--config <path>`, else `SMLQ_CONFIG_PATH` (the one environment variable the process reads, through `platform::get_env`), else `./config.json` — and `core::load_config_file` reads it into `core::Config` ([lib/core/include/core/config.hpp](../lib/core/include/core/config.hpp)): `telegram` (credentials, session directory and key, login, connect budgets, proxy, the four token buckets), `llm` (endpoint, model, system_prompt, `use_mock`), `http_mock` (endpoint: the one WireMock double, which the composition root substitutes for `llm.endpoint` when `use_mock` is set — [DEPLOYMENT](DEPLOYMENT.md#test-double-for-http-services)), `logging`, `telemetry_enabled` and `metrics_bind`. That is the whole surface. A setting for a later feature (`tts`, `image`, `storage`) is added by the change that implements it — with its validation, its line in the [CONFIGURATION.md](CONFIGURATION.md#keys) table and its key in `config.json.example` — never ahead of it.

`core::parse_config` uses nlohmann's `..._WITH_DEFAULT`, so the defaults are the struct initialisers, and does two more things before the graph is built. It rejects an unknown key by its dot path (`unknown key 'telegram.nmae'`, `config_invalid`) instead of letting nlohmann skip it into a silent default — which also covers a key an earlier build read, so a removed setting fails the start by name. And it runs `validate_config`, whose messages name the setting and never the value (credentials, `telegram.phone`, `telegram.proxy`, `telegram.tdlib_db_key`). `app::load_config` validates even the built-in defaults, so a missing `./config.json` fails closed on `telegram.api_id` instead of starting without credentials. A config error is reported on the console at `Critical` with exit code 1, before the file sink is trusted.

The defaults are pinned by tests, not by convention: `config_test.cpp` asserts every default against the literals [CONFIGURATION.md](CONFIGURATION.md#keys) documents, and asserts that `config.json.example` carries those defaults key for key (the three placeholders and `logging.file`, which the example moves to the state volume, aside). The CONFIGURATION.md table is the operator's reference; `config.json.example` is the template.

---

## Build and Test

```sh
make local-quick DOMAIN=brain PRESET=clang-22-libcxx-debug   # inner loop: build and run one domain's tests
make local-gate  PRESET=clang-22-libcxx-debug                # commit gate: format, build, all tests, lint
make format | build | test | lint                      # the gate's steps, one by one
make smoke                                             # start the installed binary with --version (no credentials)
make asan && make tsan                                 # sanitizer trees (gcc-15)
```

Test cases of one binary share fixed temp directories, so each test executable gets its own `RESOURCE_LOCK` and runs serially while different binaries run side by side (`ctest --parallel`). `make lint` builds its own tree, `build/clang-22-libcxx-lint`, with clang-tidy on every translation unit.

Two layers start the real executable. The CTest case `smlq_sfw_version_smoke` runs the built binary with `--version` in every preset; `make smoke` (CI's `test_cmd` after `make test`) runs the *installed* `dist/<preset>/bin/smlq_sfw`, so a library missing from the installed tree or the runtime image fails CI instead of the production container. Both need no `config.json`: `app::run` answers `--version` / `--help` before `Logger::Init`, and the metadata comes from `smlq_sfw/build_info.hpp` (template [cmake/build_info.hpp.in](../cmake/build_info.hpp.in), linked as `smlq_sfw::build_info`), which the root `CMakeLists.txt` writes when CMake configures, through [cmake/aw_smlq_sfw__build_info.cmake](../cmake/aw_smlq_sfw__build_info.cmake), from `VERSION`, the configure-time `CMAKE_BUILD_TYPE` / compiler / system and the git revision — `git rev-parse --short HEAD`, `-dirty` while tracked files differ from it, `unknown` without a checkout. the generated `smlq_sfw/build_info.hpp`, namespace `build`, carries `kVersion`, `kGitRevision` and the configure-time toolchain, and whatever names the build reads it: the `--version` text, the start-up `Info` record, TDLib's `application_version_`. `.git/HEAD` and `.git/index` are `CMAKE_CONFIGURE_DEPENDS`, and CMake checks those at the start of every `cmake --build`, so every commit and every `git add` reconfigures first and the revision Ninja compiles is the tree's own. (Writing it from an always-run build target, as before, was one build stale: Ninja decides what is dirty before such a target rewrites its output, so a commit that touched nothing else linked `--version` with the previous revision.) The header is rewritten only when its content changes, so an unchanged revision recompiles nothing. Every value is a function of the source tree, never of the clock or the build host, so builds of one clean revision stay deterministic. The same `version` and `revision` open the start-up `Info` record, and `application_version_` tells Telegram the version — whatever names the build reads `smlq_sfw::build_info`; a version string is never typed a second time.

Sanitizers run on every pull request and on every push to `main`, not only in a release: both workflows call the shared `reusable__common__sanitizers_cpp23` with the same inputs as the release, so a PR exercises exactly what a release would, and a memory or threading defect fails the PR that introduces it. The ASan preset disables UBSan's `vptr` check (`-fno-sanitize=vptr`) for a build reason, not a runtime one: the check makes the compiler emit a `typeinfo` reference for every type that is downcast — every `static_cast<td_api::…&>(*object)` in `channel_tg` — and TDLib is a prebuilt Conan package compiled without RTTI, whose archives carry the vtables but no `typeinfo` symbols, so those references do not link. Removing the flag fails the link of `smlq_sfw` on `typeinfo for td::td_api::message` and the other downcast types.

**Coverage is measured, then gated five points under.** `make coverage` builds `gcc-15-coverage`, runs the suite serially and reports the line coverage of `app/` and `lib/` (tests and `main.cpp` excluded) with gcovr — 88 % once the tests that asserted nothing were gone — and `min_coverage` in both workflows (83) stays within five points of that measurement, so a real drop fails CI instead of going unnoticed under a stale floor. Raise the gate with the number; never lower it to pass. The percentage means something only because every test case asserts something production code did ([AGENTS.md § Testing](../AGENTS.md#testing)): a case that is `SUCCEED()` alone, or a copy of production logic the test file defines and then checks against literals, covers nothing, so it is deleted rather than counted — and a module with no behaviour is not in the tree (§ Next Steps).

**What is pinned, and what floats.** `conan/conan.lock` pins every ConanCenter recipe of the closure, transitive ones included. `openssl` and `zlib` are direct requirements at the versions `recipes/tdlib` pins, because `libcurl`'s recipe ranges them: an unlocked resolve would otherwise pick the newest a range allows and link a second OpenSSL beside TDLib's. The two targets that touch it seed Conan differently, and that is the point. `make ci-lock-check` — which CI's lint job runs on every pull request and push — resolves the graph **against the committed lock** (`--lockfile`, `--lockfile-partial`, `--lockfile-clean`, never `--update`) and fails while the regenerated closure and the lock disagree on any recipe's `name/version`, the identity the two must share (package ids, recipe revisions and timestamps are per configuration, so one lock serves every preset). A ConanCenter range therefore resolves in CI to the version it was locked at, not to the newest release (`openssl/3.6.5` against a locked `3.3.2`); only a `conanfile.py` that disagrees with the lock is drift. `make local-lock PRESET=gcc-15-debug` is the explicit refresh: it resolves the graph unlocked with Conan `--update` and writes the lock. The one blind spot is structural: a direct requirement added or removed while another package still provides it (`civetweb` through `prometheus-cpp`, `fmt` through `spdlog`, `openssl` through `tdlib`) leaves the closure — and so the lock — unchanged, and is not reported. The first-party recipes are deliberately **not** in the lock:

| Recipes | Policy | Why |
|---|---|---|
| ConanCenter (`fmt`, `spdlog`, …) | Locked; `ci-lock-check` fails the PR on drift | Owned upstream; a new release is a deliberate act recorded in the lock |
| `aw_tpl`, `aw_tobus` | Float on the sibling's default branch; `make local-update-deps` pulls, `make install` logs the commit it packaged. Built instrumented under the sanitizer presets through their `sanitizer` option ([DEVELOPMENT § Warnings and sanitizers](DEVELOPMENT.md#warnings-and-sanitizers)) | Written alongside this project and changed with it, so a paired change is the normal case, not an incident. A version pin could not be reproducible: the version comes from a `VERSION` file that dozens of commits share, so only a git SHA identifies the code, and a SHA pin is exactly the paired-commit ceremony. A lock entry would be worse than no pin — a new sibling commit under the same `VERSION` fails `conan install` on a package id the lock no longer matches, and a `VERSION` bump is overridden by the stale lock. `make install` therefore records (`tpl=<commit> tobus=<commit>`, `--dirty` if uncommitted) instead of pinning: a release is rebuilt from the commit its build log names. |
| `tdlib` | Pinned by the commit and `sha256` in `conan/recipes/tdlib/conanfile.py`; not in the lock | The recipe is the pin — it fetches one archive by hash. A lock entry would only repeat the version and break the first `tdlib` source change. |
| GitHub Actions (`actions/checkout`, `docker/*`) | Pinned by commit SHA with the release it names in a comment; the same SHA in every workflow | The SHA is the only immutable reference a tag cannot be moved under; the comment is what a reader compares against the releases page. Bump: resolve the tag (`git ls-remote https://github.com/<owner>/<repo> <tag>`) and edit every workflow. |
| Reusable workflows (`ai-warevo/.github/...@main`) | Float on `main` by owner decision | The same reasoning as the first-party recipes: they are written alongside this repository and changed with it, so a SHA pin would be a paired-commit ceremony with nothing gained. |
| CI images (`ghcr.io/ai-warevo/smlq_sfw/ci-cpp23:<variant>`, the organisation's `ghcr.io/ai-warevo/ci-cpp23:<variant>` underneath) | Mutable tags, by owner decision; the `ubuntu:26.04` layer inside `docker/Dockerfile` and `docker/Dockerfile.prod` is pinned by index digest | `on_push__main_docker` rebuilds the project image whenever the Makefile or its `mk/` modules, `scripts/`, `conan/` or `docker/` change on `main`, so a digest pin would be stale after the next such push and need a second commit to bump. The organisation's image is rebuilt with its template for the same reason. |

`make deps` applies the lock with `--lockfile-partial`, which has to stay: the strict mode refuses every requirement the lock does not list, so with first-party recipes left out nothing would install. What the partial lock enforces, measured on this tree: version **ranges** resolve to the locked version, and an exact version that conflicts with a **locked transitive** entry is refused (`fmt/12.2.0` against `fmt/12.1.0`, which `spdlog` also requires). What it does not: a **direct-only** recipe whose exact version moved in `conanfile.py` (`ctre`), or a newly added requirement, installs silently. That gap is why `ci-lock-check` compares the two files rather than trusting `conan install`. The pinning rule ([AGENTS.md § Non-negotiable rules](../AGENTS.md#non-negotiable-rules) — Dependencies, Compose and CI) is read as covering third-party artifacts; the first-party siblings are exempt by owner decision, for the reasons above.

**Why the lock carries autotools.** `make local-lock` grew eight `build_requires` the day `libcurl` arrived (`libtool`, `automake`, `autoconf`, `m4`, `gnu-config`, `pkgconf`, `meson`, `ninja`). They are libcurl's build toolchain, not ours: ConanCenter's recipe builds libcurl with `configure` everywhere except MSVC, and its `build_requirements` pull `libtool` (which brings `automake` → `autoconf` → `m4`, plus `gnu-config`) and `pkgconf` (whose own recipe is built with `meson`, which requires `ninja`). The recipe has no option to choose CMake — `libcurl/*:use_cmake=True` is silently ignored and the closure comes out unchanged (verified with `conan lock create`), so the way to drop them would be a vendored recipe with a CMake build, re-applied at every libcurl bump; declined. They are build-time only: Conan downloads them prebuilt, they never link into `smlq_sfw`, and the Ninja our build runs is the system's (`ninja-build`), not this one. One consequence worth knowing: the recipe's CMake path — the `msvc-debug` build — maps none of the `with_*` protocol options, so "HTTP-only" holds for the Linux autotools builds (the release binary) and not for Windows.

**The same rule for the pipeline itself.** Every workflow calls the three reusable workflows with the same inputs, so a pull request builds, lints, tests and sanitises exactly what `main` and a release do — `docker_image_prefix` included, because the reusable's default is the organisation's image, which carries neither the lint tools nor the first-party Conan packages, and a PR run there would fail on the image rather than on the change. Third-party actions are pinned by SHA (table above). Permissions are the ceiling a called workflow can only narrow, so `contents: write` stays at the top of the main and release workflows for the coverage deploy and the publish job; `packages: write` is granted to the two jobs that push to GHCR and nowhere else. Release images carry **no provenance and no SBOM attestations**, on purpose: each is a second manifest per tag in GHCR and in every local pull, for an image whose content is the release binary the same job downloaded from the build's artifact. `latest` moves with every release; the version tag is the immutable one, and `docker/compose.yml` pins it. The production image itself — no `TZ`, the shared libraries it installs by name, the entrypoint check before a push — is [DEPLOYMENT § Development and production Compose](DEPLOYMENT.md#development-and-production-compose).

Every domain registers through `aw_smlq_sfw__add_domain` ([cmake/aw_smlq_sfw__add_domain.cmake](../cmake/aw_smlq_sfw__add_domain.cmake)):
`DEPS` are public (their headers reach every consumer), `PRIVATE_DEPS` are implementation-only — `Td::TdStatic` is
one, so no domain other than `channel_tg` can include TDLib. `app/tests/tdlib_leak_probe.cpp` is the executable
proof: the CTest case `tdlib_headers_are_private_to_channel_tg` builds it against the `app` and `brain` interfaces
and fails the moment TDLib's include path leaks. Domain unit tests may include their own `src/` and `tests/`
headers; that is where test support such as `FakeTdClient` lives, never in `include/`.

OS primitives are the one thing a domain never implements inline. Each lives in `lib/shared/platform` as a trio —
`include/platform/<name>.hpp`, `src/posix/<name>.cpp`, `src/win32/<name>.cpp` — listed by its `<name>` in
`PLATFORM_SOURCES`, and CMake compiles exactly one twin for the host (`src/win32/` under `WIN32`, `src/posix/`
otherwise) and fails the configure when the twin it picked is missing. No `.cpp` outside `src/posix/` and
`src/win32/` contains a platform `#if`; `app.cpp` installs signal handlers through `ScopedSignalHandlers`.
`platform` links nothing (`DEPS` empty) and never logs — `telemetry` itself depends on it — so a primitive returns
what happened and its caller logs it. This includes test support: a test header that needs the environment or a
captured stdout calls `platform::get_env` / `set_env` / `unset_env` or `platform::CaptureStream`, and
`app/tests/test_env.hpp` is a thin Catch2 adapter over them with no `#ifdef`; a new OS need in a test is a new trio,
never a preprocessor branch in the test, and a test that can only exist on one OS is added to its target under
`if(NOT WIN32)` rather than skipped by `#ifndef _WIN32`. The QR login is drawn in-process by the `qr`
domain (`lib/shared/qr`, byte mode, level M, versions 1-10, rendered as Unicode half blocks), and `channel_tg` prints it
to stderr with its own `[AUTH]` wording, so it needs no external program on `PATH`;
`platform::run_command` stays as the primitive for launching one and is asserted on both halves. The Win32 halves are fail-closed
stubs wherever they cannot do what the POSIX half does (no `SA_RESETHAND`, no echo suppression); the Win32 half
of `ensure_private_directory` creates the directory under its parent's ACL and never reports `tightened`, since a
DACL restricting it to the current user has not been exercised on a real Windows (a `ponytail:` note in the twin).
On MSVC the CRT's "secure" variants are the ones `/W4` accepts (`fopen`, `_wopen`, `getenv` are C4996): a Win32 twin
uses `getenv_s` / `_putenv_s` / `_wsopen_s`, and the Makefile's lint step skips a twin that includes `<io.h>` /
`<share.h>` or calls one of those, since they exist only in the UCRT and a check against glibc would fail on the
declaration, not the code.
The
Makefile's lint step skips the half the host does not compile, since clang-tidy cannot see a source that is in
no target — but it syntax-checks the other OS's twins that use only standard headers, which is how two
compile errors in the Win32 halves were caught.

**Windows is a supported, CI-verified target**:
every workflow builds `msvc-debug` and `msvc-release` on `windows-latest` and runs the same `make test &&
make smoke`. The runner image ships no GNU Make, so the build job passes `windows_setup_cmd: choco install
make -y` to the reusable workflow, which runs it on every build (never cache-gated). Tests stay portable
without `#ifdef` blocks of their own: OS-only scaffolding lives in `platform` and is reached from a test through
the thin Catch2 adapter `app/tests/test_env.hpp` (no `#ifdef` of its own), and a test that can only exist on one OS is added to
its target under `if(NOT WIN32)` (`platform/tests/posix_test.cpp`, `telemetry/tests/metrics_http_test.cpp`)
rather than given an unverifiable twin. `run_command` exists on both halves (`posix_spawnp` / `CreateProcessW` with CRT-compatible argument quoting, never a shell) and is asserted on both. The QR login no longer depends on it: the encoder is in-process and renders identically on Windows, where `qrencode` was the one install the operator had to make by hand.

---

## Next Steps

Alpha 1 — QR / phone / 2FA login, the receive loop, the husband + contacts filter, typing + the natural delay, the ordered shutdown and the `/health` + `/metrics` baseline — and Alpha 2 — LLM replies through llama.cpp (`core::llm::ILLMClient` as a query, `lib/infra/llm`, `brain::LlmHandler`; the echo retired from production) — are delivered: the flow is § Event Flow, the reply's request and acceptance are its LLM reply contract, and the rules are cataloged by `RULE-*` ID in [DOMAIN_RULES.md](DOMAIN_RULES.md). A delivered phase's plan is removed once its lasting decisions have a home in `docs/`; what Alpha 2 deferred — the bounded recent-context prompt and `ILLMClient::embed` — is listed in Beta 1's plan. The phase plans under `todo/` carry the product decisions and limits for what is not built yet, one document per phase, and this section is their index:

- **Beta 1 ([mvp_beta1.md](../todo/mvp_beta1.md))** — memory: `core::storage::IMemoryStore` and its `lib/infra/storage` implementation, declared by the phase.
- **Beta 2 ([mvp_beta2.md](../todo/mvp_beta2.md))** — initiative, mood and personality: `IMoodEngine`, `IProactiveEngine`, `IPersonalityEngine` behind `Handler`s, declared by the phase.
- **RC 1 ([mvp_rc1.md](../todo/mvp_rc1.md))** — voice, image, web: `ITTSClient`, `IImageGenerator` and `IWebContentSource` over `IHttpClient`, declared by the phase.
- **RC 2 ([mvp_rc2.md](../todo/mvp_rc2.md))** — user management and moderation behind `IChannelManagement`, declared by the phase.
- **Release ([mvp_release.md](../todo/mvp_release.md))** — the single-process production deployment of all of the above.

None of it is in the tree ahead of its phase. The contracts that used to be — an `ILLMClient`, an `IMemoryStore` and an `HttpClient` with every method commented out — had already drifted from these documents (`Task<GenerateResponse>` against `Task<std::expected<GenerateResponse, Error>>`, `HttpClient` against `IHttpClient`) with no compiler to notice, which is the fate of a declaration in a comment. The rule instead: a module is added by the phase that first calls it, interface, implementation or fake and one behavioural test in the same change, and its planned shape lives in the phase plans until then.
