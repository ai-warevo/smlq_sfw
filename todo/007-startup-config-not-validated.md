# 007 — Missing or invalid credentials are not rejected at startup

- **Priority:** High
- **Category:** Configuration / Fail-closed startup

## Affected files & line numbers

- `app/src/app.cpp:61-67` — `TG_API_ID`, `TG_API_HASH`, `TG_HUSBAND_ID`, `TDLIB_DATABASE_DIR` are read with silent fallbacks (`0`, `""`) and passed straight to the channel.
- `app/src/env.cpp:7-20` — helpers cannot distinguish "unset" from "invalid".
- `lib/channel_tg/src/tg_channel.cpp:197-212` — the unvalidated values are sent to TDLib.
- `lib/channel_tg/src/tg_channel.cpp:426-429` — the resulting TDLib error is logged as a generic `Error`; nothing else happens.
- `.env.example:4-5,10` — placeholders (`YOUR_API_ID`, …) parse to `0` / are accepted as a hash.
- `docs/mvp_infra.md:111` — required behaviour: "validates required values and numeric ranges, and fails closed before starting TDLib".

## Problem

With an unedited `.env`, or with no environment at all, the process starts TDLib with `api_id = 0` and an empty or placeholder `api_hash`. TDLib answers `setTdlibParameters` with error 400; the process logs one `Error` line and then idles forever with exit status undetermined. A zero `TG_HUSBAND_ID` is accepted without a warning and disables the owner allowlist entry (tasks 001, 002).

## Risk

- Misconfiguration looks like a running service; supervisors and Compose health ordering cannot detect it.
- Security-relevant settings silently degrade instead of stopping the process.

## Acceptance Criteria

- [ ] Configuration is loaded and validated in one place before any domain object is created: `api_id > 0`, `api_hash` is 32 hexadecimal characters, `husband_user_id > 0`, `tdlib_db_path` non-empty.
- [ ] Each violation is logged at `Critical` naming the variable and the rule; secret values are never logged.
- [ ] On any violation `app::run` returns a non-zero exit code without creating `ClientManager`.
- [ ] The resolved non-secret configuration is logged at `Debug` (AGENTS.md log level policy).
- [ ] Unit tests cover each rule, including the literal placeholders from `.env.example`.
