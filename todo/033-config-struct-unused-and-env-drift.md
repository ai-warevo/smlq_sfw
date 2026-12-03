# 033 — `core::Config` is unused; documented variables and defaults disagree

- **Priority:** Medium
- **Category:** Configuration / Documentation

## Affected files & line numbers

- `lib/core/include/core/config.hpp:12-57` — `ChannelConfig`, `LLMConfig`, `TTSConfig`, `ImageConfig`, `StorageConfig`, `Config`; only `TelegramConfig`'s `api_id`, `api_hash`, `tdlib_db_path`, `husband_user_id` are used.
- `lib/core/include/core/config.hpp:13-15,21,24` — `kind`, `name`, `enabled`, `phone`, `allowed_chats` are never read.
- `app/src/app.cpp:40,61-65` — the process reads exactly five variables: `LOG_LEVEL`, `TG_API_ID`, `TG_API_HASH`, `TDLIB_DATABASE_DIR`, `TG_HUSBAND_ID`.
- `README.md:67-81`, `.env.example:13,19-26`, `compose.yml:7,9-16` — document nine more: `TG_SESSION`, `LLM_BASE_URL`, `LLM_MODEL`, `EMBEDDING_MODEL`, `COMFYUI_BASE_URL`, `TTS_BASE_URL`, `MEMORY_DATABASE`, `METRICS_BIND`, `MEMORY_RETENTION_DAYS`.
- Default mismatches: `config.hpp:28` `http://localhost:6969` vs `README.md:75` `http://llama-server:6969`; `config.hpp:34` `:5002` vs `README.md:78` `http://tts:8080`; `config.hpp:40` `:7860` vs `README.md:77` `http://comfyui:8188`; `config.hpp:45` `db_data/memory.sqlite3` vs `README.md:79` `/var/lib/smlq/db/memory.sqlite3`.
- `docs/ARCHITECTURE.md:135-158` — describes a `config.toml` that does not exist.

## Problem

There are three descriptions of configuration (struct defaults, README/Compose, ARCHITECTURE.md) and they agree neither with each other nor with the code, which reads environment variables inline in the composition root. Setting most documented variables has no effect.

## Risk

Operators configure values that are ignored; later phases will pick up whichever default happens to be nearest.

## Acceptance Criteria

- [ ] One loader builds the configuration object from the environment, validates it (task 007), and is the only caller of `getenv`.
- [ ] Struct fields and documented variables are reduced to what the current phase reads; future-phase settings are added with the feature that uses them.
- [ ] Every remaining default is identical in `config.hpp`, `README.md`, `.env.example`, and `compose.yml`; a unit test asserts the defaults.
- [ ] The `config.toml` section of `docs/ARCHITECTURE.md` is replaced by the real mechanism.
