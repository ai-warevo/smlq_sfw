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
- **LLM:** Gemma 3 12B IT abliterated via llama.cpp (port 6969; local GGUF + mmproj files)
- **Photos:** ComfyUI (Flux 2 Klein, Krea2)
- **Memory:** SQLite (future: PostgreSQL)
- **Containerization:** Docker

## Quick Start

One input — `config.json` (copy the example, fill `telegram.api_id` and `telegram.api_hash`) — and four ways to run. `make help` lists every target; the variables below are `COMPOSE_LLM=<cpu|gpu|integration>`, `COMPOSE_OBS=1` and `COMPOSE_GPU=1`.

### From source — the bot on your host

```bash
cp config.json.example config.json
make ext-deps PRESET=clang-22-libcxx-debug     # msvc-debug on Windows; the toolchains: docs/DEVELOPMENT.md
make deps PRESET=clang-22-libcxx-debug         # clones ../tpl and ../tobus beside the checkout if missing
make build PRESET=clang-22-libcxx-debug
make test PRESET=clang-22-libcxx-debug
make smoke PRESET=clang-22-libcxx-debug        # --version and --help, no credentials
make local-run PRESET=clang-22-libcxx-debug    # the bot itself: QR login in the terminal
```

### Local Docker — the whole stack

Docker with the compose plugin, and the GGUFs (the model and its projector) in `./data/llm`. The first start builds the development image.

```bash
make local-docker-models                               # once per host: GGUFs + chat template into the models volume; prints their SHA-256
make local-docker-up COMPOSE_LLM=gpu COMPOSE_OBS=1     # development container + llama-server-gpu + Prometheus + Grafana
make local-docker-shell                                # bash in the container — start the bot from here
```

`smlq_sfw` under `local` is the development container (source mounted, `bash`), not the bot; `COMPOSE_LLM=cpu` picks the CPU server, and the container waits for the server's health check. `llm.endpoint` in `config.json` must name the server you started (`http://llama-server-gpu:6969` or `http://llama-server-cpu:6969`). Grafana opens at <http://127.0.0.1:3000/> with `"metrics_bind": "0.0.0.0:9090"` in `config.json` — the dashboard is the home page. ComfyUI and Piper are in the graph but no bot code calls them yet, so no target enables them; the raw form starts everything:

```bash
docker compose --project-directory . -f docker/compose.yml -f docker/compose.local.yml -f docker/profiles/llm-gpu.yml \
  --profile gpu --profile observability --profile comfyui --profile tts up -d
```

`make local-docker-down` stops every local service, the WireMock double included.

### Production — the release image

```bash
make prod-models                                  # the same models volume, once per host
make prod-up COMPOSE_LLM=cpu COMPOSE_OBS=1        # the bot from ghcr.io/ai-warevo/smlq_sfw:<VERSION>: read-only, restart always, beside llama-server-cpu and the dashboards
make prod-login                                   # first login: stop the bot, run its entrypoint once with a TTY (QR by default), start it again
make prod-logs                                    # follow the bot; make prod-shell for a bash inside
make prod-down                                    # stop every service of every profile
```

`COMPOSE_LLM=gpu` for the CUDA server; `COMPOSE_LLM=integration` is refused here — the WireMock double never reaches a production graph.

### The bot on the host against a container

```bash
make local-wiremock-up                  # the WireMock double on 127.0.0.1:8080 — a deterministic LLM, no model needed
make local-docker-llm COMPOSE_GPU=1     # or the real server, published on 127.0.0.1:6969
make local-run PRESET=gcc-15-debug      # llm.use_mock + http_mock.endpoint for the double, llm.endpoint for the server
```

Every target, its variables and the scenario files: [Deployment](docs/DEPLOYMENT.md#compose-services). Settings and secrets: [Configuration](docs/CONFIGURATION.md). The developer loop: [Development](docs/DEVELOPMENT.md#build-loop) and [Contributing](docs/CONTRIBUTING.md).

## Documentation

- [Architecture](docs/ARCHITECTURE.md) — module boundaries, event flow, and composition rules
- [Configuration](docs/CONFIGURATION.md) — every `config.json` key, default, validation rule, and secret policy
- [Deployment](docs/DEPLOYMENT.md) — Docker Compose profiles, external services, the observability dashboards, first login, proxy, and session storage
- [Runtime](docs/RUNTIME.md) — CLI flags, build metadata, exit codes, health, and metrics
- [Development](docs/DEVELOPMENT.md) — toolchains, presets, Make targets, Conan, lint, and local workflow
- [Contributing](docs/CONTRIBUTING.md) — contribution and pull request expectations
- [Coding conventions](docs/CODING_CONVENTIONS.md) — logging, formatting, errors, types, processes, comments and the rules every test follows
- [Dependencies](docs/DEPENDENCIES.md) — dependency versions and license obligations
- [Roadmap](docs/ARCHITECTURE.md#next-steps) — the phases not built yet (memory, initiative, media, management, release), one plan per phase under `todo/`
- [Domain rules](docs/DOMAIN_RULES.md) — every access, filter, rate and content rule by stable `RULE-*` ID, with the test that pins it

## License

MIT
