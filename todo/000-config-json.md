# 042 — Migrate structured runtime configuration from `.env` to `config.json`

- **Priority:** Medium
- **Category:** Configuration / Maintainability

## Affected files & line numbers

- `app/src/app.cpp` (`run()`) — manual env-var parsing boilerplate (`load_rate`, `TG_*` lookups) grows linearly with every new nested setting.
- `app/include/smlq_sfw/app/env.hpp`, `app/src/env.cpp`, `app/tests/env_test.cpp` — flat key-value parser ill-suited for nested structures (per-tier rate limits, LLM providers, retry policies).
- `lib/core/include/smlq_sfw/core/config.hpp` — `TelegramConfig` and `RateLimitConfig` lack JSON deserialization (`from_json`).
- `.env.example`, `compose.yml`, `README.md` — cluttered with non-secret tuning parameters duplicated across env files and compose `environment:` blocks.

## Problem

All runtime settings—including structured tuning knobs such as two-tier rate limits (`contact_rate`, `husband_rate`, `outbound_rate`)—are currently passed via flat `.env` variables and manually parsed in `app/src/app.cpp`:

1. Adding each new structured setting requires duplicating boilerplate across `app.cpp`, `.env.example`, `compose.yml`, and `README.md`.
2. Flat `KEY=VALUE` variables scale poorly for hierarchical config (per-tier burst/refill pairs, future LLM/memory/channel blocks) and lack schema/type validation at load time.
3. Secrets (`TG_API_ID`, `TG_API_HASH`, `TG_PHONE`, API keys) are mixed in the same file as non-sensitive behavioral tuning.

## Risk

- Configuration drift between `.env.example`, `compose.yml`, and C++ defaults causes silent misconfiguration on deployment.
- `app/src/app.cpp` becomes a monolithic parsing dump as new modules (LLM, memory, media) are added.

## Acceptance Criteria

- [ ] Non-secret runtime configuration is loaded from `config.json` (path configurable via `--config` CLI flag or `SMLQ_CONFIG_PATH` env var, defaulting to `./config.json`) using `nlohmann::json`.
- [ ] `NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT` (or explicit `from_json` with validation) is implemented for `RateLimitConfig`, `TelegramConfig`, and root `AppConfig`, preserving sensible defaults when optional keys are omitted.
- [ ] Invalid JSON syntax, wrong field types, or out-of-range values (e.g., `burst == 0`, negative `refill_per_sec`) fail fast on startup with a clear `core::ErrorCode` message.
- [ ] Secrets (`TG_API_ID`, `TG_API_HASH`, `TG_PHONE`, API tokens) remain in `.env` / environment variables and override or populate secret fields without being stored in `config.json`.
- [ ] `config.example.json` is added to the repository; `.env.example` and `compose.yml` are cleaned up to contain only secrets, paths, and volume mounts (`./config.json:/app/config.json:ro`).
- [ ] Unit tests cover valid `config.json` parsing, partial config fallback to defaults, malformed JSON / invalid value rejection, and env-secret overlay.
