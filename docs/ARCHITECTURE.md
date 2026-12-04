# smlq_sfw Architecture

## Overview

Modular C++23 Telegram bot with TDLib — clean domain boundaries, Event Bus (aw::tobus), and observability first.

**Alpha 1 scope**: Auth + echo via private chat

**Future**: Discord, LLM, memory (SQLite → pgvector), TTS, image generation

---

## Directory Structure

```
smlq_sfw/
├── app/                          # Executable entry point
│   ├── include/app/
│   │   └── app.hpp               # int run(Config)
│   ├── src/
│   │   ├── main.cpp              # CLI args → config → app::run
│   │   └── app.cpp               # Wiring: logger, bus, channel, brain, shutdown
│   └── tests/
│       ├── app_test.cpp          # app::run smoke test
│       └── tdlib_leak_probe.cpp  # Compile-time guard: TDLib headers stay private to channel_tg
│
├── lib/core/                     # smlq_sfw::core — domain contracts
│   ├── include/core/
│   │   ├── channel/
│   │   │   ├── ichannel.hpp      # IChannel interface
│   │   │   ├── message.hpp       # IncomingMessage, OutgoingMessage, Attachment
│   │   │   └── events.hpp        # MessageReceivedEvent, SendMessageCommand
│   │   ├── storage/
│   │   │   └── imemory_store.hpp # IMemoryStore interface (future SQLite/pgvector)
│   │   ├── llm/
│   │   │   └── illm_client.hpp   # ILlmClient, ITtsClient, IImageGen (future)
│   │   ├── config.hpp            # Config, TelegramConfig, OwnerConfig structs
│   │   ├── error.hpp             # ErrorCode enum, Error struct, std::expected
│   │   └── types.hpp             # UserId, ChatId, MessageId, TraceId (strong types)
│   └── tests/
│       └── core_test.cpp         # Smoke test for types and config
│
├── lib/telemetry/                # smlq_sfw::telemetry — logging, metrics, tracing
│   ├── include/telemetry/
│   │   └── logger.hpp            # Logger (spdlog) + Trace/Debug/Info/Warn/Error/Critical
│   ├── src/
│   │   └── logger.cpp            # Init/Shutdown, console+file sinks
│   └── tests/
│       └── telemetry_test.cpp    # Logger initialization and level filtering
│
├── lib/net/                      # smlq_sfw::net — HTTP client (libcurl wrapper)
│   ├── include/net/
│   │   └── http_client.hpp       # HttpClient (future: for llama/comfy/tts)
│   └── tests/
│       └── net_test.cpp          # Stub test (implementation deferred)
│
├── lib/channel_tg/               # smlq_sfw::channel_tg — TDLib integration
│   ├── include/channel_tg/
│   │   └── tg_channel.hpp        # create_channel — the only public header, and it is TDLib-free
│   ├── src/                      # private: TDLib types stop here
│   │   ├── td_client.hpp         # ITdClient seam: send(request_id, function), receive(timeout)
│   │   ├── td_client.cpp         # td::ClientManager behind ITdClient — the only TU including td/telegram/Client.h
│   │   ├── tg_channel_factory.hpp # Injected environment (QR renderer, console input, client, clock) + make_channel
│   │   └── tg_channel.cpp        # TDLib auth, receive loop, message filtering (talks to ITdClient only)
│   └── tests/
│       ├── testing.hpp           # FakeTdClient, FakeClock, make_test_channel — test support, never public
│       ├── channel_tg_test.cpp   # Factory creates TgChannel
│       └── test_tg_channel.cpp   # Drives start(), the receive loop and stop() through the fake client
│
├── lib/storage/                  # smlq_sfw::storage — persistence
│   ├── include/storage/
│   │   └── sqlite_memory_store.hpp # SqliteMemoryStore : public core::IMemoryStore
│   └── tests/
│       └── storage_test.cpp      # Stub test (SQLite integration deferred)
│
├── lib/llm/                      # smlq_sfw::llm — AI service clients
│   ├── include/llm/
│   │   ├── llama_client.hpp      # LlamaClient : public core::ILlmClient
│   │   ├── comfy_client.hpp      # ComfyClient : public core::IImageGen
│   │   └── tts_client.hpp        # TtsClient : public core::ITtsClient
│   └── tests/
│       └── llm_test.cpp          # Stub test (AI integrations deferred)
│
└── lib/brain/                    # smlq_sfw::brain — business logic orchestrator
    ├── include/brain/
    │   └── orchestrator.hpp      # Orchestrator subscribes to MessageReceivedEvent
    ├── src/
    │   └── orchestrator.cpp      # Echo handler: typing + 1.5-3s delay + reply
    └── tests/
        └── brain_test.cpp        # Stub test (echo handler implementation pending)
```

---

## Module Dependencies

```
app
 ├─> core
 ├─> telemetry
 ├─> channel_tg ───> core + telemetry + TDLib + ctre
 └─> brain ───────> core + telemetry + aw::tobus

brain ───> core + telemetry + aw::tobus
channel_tg ───> core + telemetry + TDLib + ctre
storage ───> core + telemetry + SQLite (future)
llm ───> core + telemetry + net
net ───> telemetry + libcurl
telemetry ───> spdlog
core ───> aw::tpl + nlohmann_json + fmt + ctre
```

No circular dependencies; core defines contracts, domains implement them.

---

## Event Flow (Alpha 1)

1. **TgChannel** receives TDLib update → filters (owner, private, text, dedupe)
2. **TgChannel** publishes `MessageReceivedEvent{trace_id, user_id, chat_id, text}` to `aw::tobus::InProcessBus`
3. **Brain::Orchestrator** subscribes to events → echo handler:
   - Log received message
   - Send typing action
   - Sleep 1.5–3s (random)
   - Publish `SendMessageCommand{trace_id, chat_id, text}`
4. **TgChannel** subscribes to commands → calls TDLib sendMessage

---

## Observability

- **Logs**: spdlog console (colored) + file (`smlq_sfw.log`), JSON structured output
- **Metrics and health**: prometheus-cpp HTTP server on `metrics_bind` (config.json, default `127.0.0.1:9090`, disabled by `telemetry_enabled=false`). Domains report through `core::ITelemetry`; `telemetry::Telemetry` implements it.
  - `/metrics`: all metrics and the health gauges
  - `/health`: `tg_health_authorized`, `tg_health_uptime_seconds`, `tg_health_last_received_timestamp_seconds`, `tg_health_last_sent_timestamp_seconds`; container health checks grep `tg_health_authorized 1`
  - `tg_messages_received_total{status="accepted|filtered"}`
  - `tg_messages_sent_total{status="ok|error|dropped"}`
  - `tg_message_processing_seconds` (histogram, message received → reply published)
  - Labels are enums; never chat or user ids
- **Tracing**: 16-char hex `trace_id` per message, carried through Event Bus

---

## Configuration

`config.toml`:

```toml
[telegram]
api_id = 12345
api_hash = "abc123..."
phone = "+1234567890"
db_path = "data/tdlib_db"

[owner]
user_ids = [123456789]

[logging]
level = "info"
file = "smlq_sfw.log"

[metrics]
enabled = true
bind = "127.0.0.1:9090"   # config.json keys: telemetry_enabled, metrics_bind
```

Parsed into `core::Config` struct, validated at startup.

---

## Build and Test

```sh
make quick DOMAIN=brain PRESET=clang-22-libcxx-debug   # inner loop: build and run one domain's tests
make gate  PRESET=clang-22-libcxx-debug                # commit gate: format, build, all tests, lint
make format | build | test | lint                      # the gate's steps, one by one
make asan && make tsan                                 # sanitizer trees (gcc-15)
```

Test cases of one binary share fixed temp directories, so each test executable gets its own `RESOURCE_LOCK` and runs serially while different binaries run side by side (`ctest --parallel`). `make lint` builds its own tree, `build/clang-22-libcxx-lint`, with clang-tidy on every translation unit.

Every domain registers through `aw_smlq_sfw__add_domain` ([cmake/aw_smlq_sfw__add_domain.cmake](../cmake/aw_smlq_sfw__add_domain.cmake)):
`DEPS` are public (their headers reach every consumer), `PRIVATE_DEPS` are implementation-only — `Td::TdStatic` is
one, so no domain other than `channel_tg` can include TDLib. `app/tests/tdlib_leak_probe.cpp` is the executable
proof: the CTest case `tdlib_headers_are_private_to_channel_tg` builds it against the `app` and `brain` interfaces
and fails the moment TDLib's include path leaks. Domain unit tests may include their own `src/` and `tests/`
headers; that is where test support such as `FakeTdClient` lives, never in `include/`.

---

## Next Steps (Task 06 Alpha 1)

1. ✅ Modular structure — `lib/{core,telemetry,net,channel_tg,storage,llm,brain}`
2. ✅ Production logger — spdlog with C++23 std::format + std::source_location
3. **TODO**: TDLib auth (QR → phone → 2FA)
4. **TODO**: TDLib receive loop → `MessageReceivedEvent`
5. **TODO**: Message filtering (owner, private, text, dedupe)
6. **TODO**: Brain echo handler with typing + delay
7. **TODO**: Graceful shutdown (SIGINT/SIGTERM)
8. ✅ Health state and metrics baseline — `core::ITelemetry`, `telemetry::Telemetry`, `/health` + `/metrics`
9. **TODO**: End-to-end fake tests (MockChannel, MockBus)

**Status**: Foundation ready. Auth and echo implementation next.
