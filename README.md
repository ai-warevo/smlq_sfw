# ❤️ aw::smlq_sfw

> **Virtual Wife** — an AI character (Samantha Lambarquni) that communicates like a human, generates photos, remembers context, and takes initiative. Trigger word: `smlq_sfw`.

[![C++23](https://img.shields.io/badge/C++-%2300599C.svg?logo=c%2B%2B&logoColor=white)](https://cppreference.com)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](https://opensource.org/licenses/MIT)
[![Coverage](https://raw.githubusercontent.com/ai-warevo/smlq_sfw/refs/heads/badges/coverage.svg)](https://ai-warevo.github.io/smlq_sfw/coverage/)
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
- **LLM:** Gemma 3 12B IT abliterated via llama.cpp (port 6969; local GGUF + mmproj files)
- **Photos:** ComfyUI (Flux 2 Klein, Krea2)
- **Memory:** SQLite (future: PostgreSQL)
- **Containerization:** Docker

## Quick Start

`config.json` is the only input — copy the example and fill `telegram.api_id` and `telegram.api_hash`.

```bash
make deps PRESET=clang-22-libcxx-debug && make build PRESET=clang-22-libcxx-debug   # msvc-debug on Windows
make test PRESET=clang-22-libcxx-debug && make smoke PRESET=clang-22-libcxx-debug
make local-run PRESET=clang-22-libcxx-debug                                        # the bot: QR login in the terminal
```

Or the release image in Docker, beside the CPU model server:

```bash
make prod-models                             # GGUFs from ./data/llm into the models volume, once per host
make prod-up COMPOSE_LLM=cpu                 # the bot, read-only, restart always
make prod-login                              # first login with a TTY
```

The development container, the WireMock double, the dashboards, a host-run bot against a container — every way to run is in [Deployment](docs/DEPLOYMENT.md#ways-to-run); toolchains, presets and every target in [Development](docs/DEVELOPMENT.md#build-loop).

## Documentation

- [Architecture](docs/ARCHITECTURE.md) — module boundaries, event flow, and composition rules
- [Configuration](docs/CONFIGURATION.md) — every `config.json` key, default, validation rule, and secret policy
- [Deployment](docs/DEPLOYMENT.md) — the ways to run, the release image in Compose with a model server, first login, proxy, and session storage
- [Running locally](docs/LOCAL.md) — the bot built on the host, the development container, and a host-run bot against the WireMock double or a containerised model server
- [Docker Compose](docs/DOCKER.md) — the scenarios and their rules, the overlays, profiles and external services, the observability dashboards
- [Runtime](docs/RUNTIME.md) — CLI flags, build metadata, exit codes, health, and metrics
- [Development](docs/DEVELOPMENT.md) — toolchains, presets, Make targets, Conan, lint, and local workflow
- [Contributing](docs/CONTRIBUTING.md) — contribution and pull request expectations
- [Coding conventions](docs/CODING_CONVENTIONS.md) — logging, formatting, errors, types, processes, comments and the rules every test follows
- [Dependencies](docs/DEPENDENCIES.md) — dependency versions and license obligations
- [Roadmap](docs/ROADMAP.md) — the phases not built yet (memory, initiative, media, management, release), one plan per phase under `todo/`
- [Domain rules](docs/DOMAIN_RULES.md) — every access, filter, rate and content rule by stable `RULE-*` ID, with the test that pins it
- [API reference](https://ai-warevo.github.io/smlq_sfw/docs/) — every file's role, rendered from the source's `@file` blocks by `make docs` and published with the [coverage report](https://ai-warevo.github.io/smlq_sfw/coverage/) on every push to `main`

## License

MIT
