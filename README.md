# ❤️ aw::smlq_sfw

> **Virtual Wife** — an AI character (Samantha Lambarquni) that communicates like a human, generates photos, remembers context, and takes initiative. Trigger word: `smlq_sfw`.

[![C++23](https://img.shields.io/badge/C++-%2300599C.svg?logo=c%2B%2B&logoColor=white)](https://cppreference.com)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](https://opensource.org/licenses/MIT)
[![Coverage](https://raw.githubusercontent.com/ai-warevo/smlq_sfw/refs/heads/badges/coverage.svg)](https://ai-warevo.github.io/smlq_sfw)
<br />
[![PR Build](https://github.com/ai-warevo/smlq_sfw/actions/workflows/on_pr__main.yml/badge.svg)](https://github.com/ai-warevo/smlq_sfw/actions/workflows/on_pr__main.yml)
[![Release](https://github.com/ai-warevo/smlq_sfw/actions/workflows/on_wfd__release.yml/badge.svg)](https://github.com/ai-warevo/smlq_sfw/actions/workflows/on_wfd__release.yml)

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
    end
```

Four bounded contexts run in one binary during MVP:

| Context | Responsibility |
|---|---|
| **Channel** | Telegram (TDLib userbot) — auth, receive loop, message filter, send |
| **Brain** | Central orchestrator — personality, memory, mood, proactive behavior, prompt assembly, semantic search |
| **External Services** | HTTP adapters to LLM (llama.cpp), photo generation (ComfyUI), TTS |
| **Infrastructure** | Event Bus (`aw::tobus::InProcessBus`), async library, HTTP client |

All MVP phases run in one process. The scaling path can split them into Docker containers with TCP/HTTP/Redis/RabbitMQ transport while keeping events and interfaces stable.

## Tech Stack

- **Language:** C++23
- **Build:** Make, CMake, Ninja, Conan
- **Telegram:** TDLib (userbot, QR or phone-code auth)
- **LLM:** Qwen3-VL-8B via llama.cpp (port 6969)
- **Photos:** ComfyUI (Flux 2 Klein, Krea2)
- **Memory:** SQLite (future: PostgreSQL)
- **Containerization:** Docker

## Quick Start

Copy the example configuration, install external dependencies, build, test, and run the smoke check. Use an explicit preset: `clang-22-libcxx-debug` on Linux or `msvc-debug` on Windows.

```bash
cp config.json.example config.json
make ext-deps PRESET=clang-22-libcxx-debug
make deps PRESET=clang-22-libcxx-debug
make build PRESET=clang-22-libcxx-debug
make test PRESET=clang-22-libcxx-debug
make smoke PRESET=clang-22-libcxx-debug
```

See [Configuration](docs/CONFIGURATION.md) before starting the bot with Telegram credentials. For Docker deployment and first login, see [Deployment](docs/DEPLOYMENT.md). Developers should read [Development](docs/DEVELOPMENT.md) and [Contributing](docs/CONTRIBUTING.md).

## Documentation

- [Architecture](docs/ARCHITECTURE.md) — module boundaries, event flow, and composition rules
- [Configuration](docs/CONFIGURATION.md) — every `config.json` key, default, validation rule, and secret policy
- [Deployment](docs/DEPLOYMENT.md) — Docker Compose profiles, external services, first login, proxy, and session storage
- [Runtime](docs/RUNTIME.md) — CLI flags, build metadata, exit codes, health, and metrics
- [Development](docs/DEVELOPMENT.md) — toolchains, presets, Make targets, Conan, lint, and local workflow
- [Contributing](docs/CONTRIBUTING.md) — contribution and pull request expectations
- [Coding conventions](docs/CODING_CONVENTIONS.md) — logging, formatting, errors, types, processes, comments and the rules every test follows
- [Dependencies](docs/DEPENDENCIES.md) — dependency versions and license obligations
- [Project context](docs/PROJECT_CONTEXT.md) — product decisions and roadmap phases
- [Phase plans](docs/mvp_alpha2.md) — Alpha 2 (LLM), Beta 1 (memory), Beta 2 (initiative, emotions), RC 1 (photo, voice, web), RC 2 (user management), Release: the plan for what is not built yet, one document per phase
- [Domain rules](docs/DOMAIN_RULES.md) — every access, filter, rate and content rule by stable `RULE-*` ID, with the test that pins it

## License

MIT
