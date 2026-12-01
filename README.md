# ❤️ aw::smlq_sfw

> **Virtual Wife** — an AI character (Samantha Lambarquni) that communicates like a human, generates photos, remembers context, and takes initiative. Trigger word: `smlq_sfw`.

[![C++23](https://img.shields.io/badge/C%2B%2B-23-00599C.svg)](https://cppreference.com)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](https://opensource.org/licenses/MIT)

## What it does

- **Communicates like a human** — meaningful replies, typing simulation, natural dialogue
- **Generates photos** — sends them to chat on request or schedule
- **Remembers context** — conversation history, facts about the user, past discussions
- **Takes initiative** — writes first, asks how you are, shares thoughts
- **Analyzes public content** — reads, tracks topics, can discuss
- **Generates voice messages** — TTS speech synthesis from text

## Architecture

Four bounded contexts, all in a single binary during MVP:

| Context | Responsibility |
|---|---|
| **Channel** | Telegram (TDLib userbot) — primary adapter |
| **Brain** | Central orchestrator — personality, memory, mood, proactive behavior, prompt assembly, semantic search |
| **External Services** | HTTP adapters to LLM (llama.cpp), photo generation (ComfyUI), TTS |
| **Infrastructure** | Event Bus (`aw::tobus::InProcessBus`), async library, HTTP client |

All MVP phases run in one process. Scaling path: split into Docker containers with TCP/HTTP/Redis/RabbitMQ transport (events and interfaces stay the same).

## Tech Stack

- **Language:** C++23
- **Build:** CMake, Ninja, Conan
- **Telegram:** TDLib (userbot)
- **LLM:** Qwen3-VL-8B via llama.cpp (port 6969)
- **Photos:** ComfyUI (Flux 2 Klein, Krea2)
- **Memory:** SQLite or PostgreSQL (TODO: FIXME || FIXME: TODO)
- **Containerization:** Docker

## Quick Start

```bash
cp .env.example .env
make deps PRESET=gcc-15-debug
make build PRESET=gcc-15-debug
make test PRESET=gcc-15-debug
```

## License

MIT
