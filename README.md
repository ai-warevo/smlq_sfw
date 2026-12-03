# ❤️ aw::smlq_sfw

> **Virtual Wife** — an AI character (Samantha Lambarquni) that communicates like a human, generates photos, remembers context, and takes initiative. Trigger word: `smlq_sfw`.

[![C++23](https://img.shields.io/badge/C%2B%2B-23-00599C.svg)](https://cppreference.com)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](https://opensource.org/licenses/MIT)

## What it does

- **Communicates like a human** — meaningful replies, typing simulation, natural dialogue
- **Generates photos** — sends them to chat on request or schedule (ComfyUI, future)
- **Remembers context** — conversation history, facts about the user, past discussions (future)
- **Takes initiative** — writes first, asks how you are, shares thoughts (future)
- **Analyzes public content** — reads, tracks topics, can discuss (future)
- **Generates voice messages** — TTS speech synthesis from text (future)

## Architecture

```mermaid
graph TB
    subgraph External[External services]
        LLM[llama-server :6969]
        Comfy[ComfyUI HTTP]
        TTS[TTS HTTP sidecar]
    end
    subgraph App[smlq_sfw single process]
        Bus[aw::tobus::InProcessBus]
        TG[Telegram Channel / TDLib]
        Brain[Brain / Orchestrator]
        Clients[HTTP service adapters]
        Store[SQLite store]
        TG -->|MessageReceivedEvent| Bus
        Bus -->|subscribes| Brain
        Brain -->|SendMessageCommand| Bus
        Bus -->|dispatch| TG
        Brain --> Clients
        Brain --> Store
        Clients --> LLM
        Clients --> Comfy
        Clients --> TTS
    end
```

Four bounded contexts, all in a single binary during MVP:

| Context | Responsibility |
|---|---|
| **Channel** | Telegram (TDLib userbot) — auth, receive loop, message filter, send |
| **Brain** | Central orchestrator — personality, memory, mood, proactive behavior, prompt assembly, semantic search |
| **External Services** | HTTP adapters to LLM (llama.cpp), photo generation (ComfyUI), TTS |
| **Infrastructure** | Event Bus (`aw::tobus::InProcessBus`), async library, HTTP client |

All MVP phases run in one process. Scaling path: split into Docker containers with TCP/HTTP/Redis/RabbitMQ transport (events and interfaces stay the same).

## Tech Stack

- **Language:** C++23
- **Build:** Make, CMake, Ninja, Conan
- **Telegram:** TDLib (userbot, QR-first auth)
- **LLM:** Qwen3-VL-8B via llama.cpp (port 6969)
- **Photos:** ComfyUI (Flux 2 Klein, Krea2)
- **Memory:** SQLite (future: PostgreSQL)
- **Containerization:** Docker

## Configuration

| Env var | Required | Description |
|---|---|---|
| `TG_API_ID` | Yes | Telegram API ID from [my.telegram.org](https://my.telegram.org/apps) |
| `TG_API_HASH` | Yes | Telegram API hash from [my.telegram.org](https://my.telegram.org/apps) |
| `TG_HUSBAND_ID` | Yes | Owner user ID (full access, including NSFW via ComfyUI) |
| `TG_SESSION` | No | TDLib session filename (default: `my_userbot_session`) |
| `TG_CONTACT_RATE_BURST` / `TG_CONTACT_RATE_REFILL_PER_SEC` | No | Per-contact inbound token bucket (default: `3` / `0.3333`) |
| `TG_HUSBAND_RATE_BURST` / `TG_HUSBAND_RATE_REFILL_PER_SEC` | No | Husband inbound token bucket (default: `20` / `2`) |
| `TG_OUTBOUND_RATE_BURST` / `TG_OUTBOUND_RATE_REFILL_PER_SEC` | No | Global outbound ceiling across all chats (default: `20` / `20`) |
| `LOG_LEVEL` | No | TRACE, DEBUG, INFO (default), WARN, ERROR, CRITICAL |
| `TDLIB_DATABASE_DIR` | No | TDLib session directory (default: `data/tdlib_db`) |
| `LLM_BASE_URL` | No | llama.cpp endpoint (default: `http://llama-server:6969`) |
| `LLM_MODEL` | No | Path to GGUF model |
| `COMFYUI_BASE_URL` | No | ComfyUI endpoint (default: `http://comfyui:8188`) |
| `TTS_BASE_URL` | No | TTS sidecar endpoint (default: `http://tts:8080`) |
| `MEMORY_DATABASE` | No | SQLite path (default: `/var/lib/smlq/db/memory.sqlite3`) |
| `METRICS_BIND` | No | Prometheus bind address (default: `127.0.0.1:9090`) |
| `MEMORY_RETENTION_DAYS` | No | Message retention period (default: `365`) |

Access control: only the husband (`TG_HUSBAND_ID`) and saved Telegram contacts can message the bot. Everyone else is silently blocked.

## Quick Start

```bash
cp .env.example .env
make ext-deps PRESET=gcc-15-debug
make deps PRESET=gcc-15-debug
make build PRESET=gcc-15-debug
make test PRESET=gcc-15-debug
make run PRESET=gcc-15-debug
```

`make build`/`make test` do not re-package dependencies. `make deps` writes `build/<preset>/.deps.stamp` and re-runs automatically when `conan/conanfile.py`, `conan/conan.lock` or the preset's Conan profile change. Re-run `make deps` manually (after `make update-deps`, or by deleting the stamp) when `../tpl` or `../tobus` change, or after `make clean`.

## License

MIT
