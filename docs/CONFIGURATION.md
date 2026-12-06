# Configuration

All settings live in `config.json`; copy [`config.json.example`](../config.json.example) before running the bot. Environment variables and `.env` are not used for settings. The only environment input is `SMLQ_CONFIG_PATH`, which selects the configuration file when `--config` is absent.

In Compose, the file is mounted read-only at `/app/config.json`. It contains secrets, so it is git-ignored and excluded from the Docker image.

## Keys

| Key | Description |
|---|---|
| `telegram.api_id`, `telegram.api_hash` | Telegram API credentials from [my.telegram.org](https://my.telegram.org/apps) (required). The id must be positive and the hash exactly 32 hexadecimal characters. |
| `telegram.phone` | Account number in international form (`+15551234567`) for code login instead of QR. Default empty, which selects QR login. Never logged. |
| `telegram.husband_user_id` | Owner user ID with full access; required and positive. |
| `telegram.tdlib_db_path` | TDLib session directory. It is created owner-only on POSIX systems; an existing directory open to group or others is restricted with a warning. |
| `telegram.tdlib_db_key` | Hex-encoded TDLib database key. Generate one with `openssl rand -hex 32`. Default empty uses TDLib's published default key and produces a warning. The value must be even-length hex and at least 16 bytes; it is never logged. |
| `telegram.auth_max_attempts` | Rejected login code or 2FA password attempts before the channel fails (default `3`). |
| `telegram.connect_timeout_sec` | Seconds in one connection window before another attempt opens (default `60`). |
| `telegram.connect_attempts` | Connection windows tolerated before terminal failure (default `5`). Reaching `ready` resets the count. |
| `telegram.receive_failure_limit` | Consecutive receive iterations that may fail before the channel terminates (default `3`). |
| `telegram.proxy` | Telegram proxy share link for MTProto or SOCKS5, or empty for a direct connection. See [Proxy](DEPLOYMENT.md#proxy). Secrets and credentials are never logged. |
| `telegram.contact_rate`, `telegram.husband_rate` | Inbound token buckets per contact and owner, each with `burst` and `refill_per_sec`. Defaults are `3`/`1/3` and `20`/`2`. |
| `telegram.message_rate` | Per-chat outgoing `sendMessage` bucket (default `burst=2`, `refill_per_sec=1/3`). |
| `telegram.outbound_rate` | Process-wide bucket shared by throttled outbound requests (default `burst=20`, `refill_per_sec=1/3`). A TDLib 429 pauses the bucket for the stated retry-after. |
| `logging.level` | `TRACE`, `DEBUG`, `INFO`, `WARN`, `ERROR`, or `CRITICAL`, case-insensitive. Default `INFO`. |
| `logging.file` | Appended rotating log file, default `smlq_sfw.log`; empty means stdout only. A missing parent directory is created. |
| `logging.max_size_mb`, `logging.max_files` | Rotation size and retained rotated files. Defaults are `16` MiB and `3`. |
| `telemetry_enabled` | Enables `/metrics` and `/health` (default `true`). Disabling it also fails the container health check. |
| `metrics_bind` | HTTP endpoint address, default `127.0.0.1:9090`; must be `host:port` with port 1–65535 when telemetry is enabled. |

Omitted keys keep built-in defaults, and `config.json.example` carries exactly those defaults. Unknown keys are rejected by path, so a typo never silently takes a default. The obsolete `llm`, `tts`, `image`, and `storage` sections are rejected until a feature reads them.

## Validation

The loader rejects invalid JSON, wrong types, missing required credentials, and out-of-range values. Rate limits require both `burst` and `refill_per_sec`, and both must be positive. A proxy must be a supported share link with `server` and a valid port; MTProto also requires `secret`.

The config path is selected in this order:

1. `--config <path>` or `--config=<path>`
2. `SMLQ_CONFIG_PATH`
3. `./config.json`

The example uses container paths such as `/var/lib/smlq/tdlib_db`; change them for local runs. A missing configuration file aborts startup because credentials have no built-in defaults.

## Security rules

Never log or commit Telegram API hashes, phone numbers, QR login links, login codes, 2FA passwords, TDLib database keys, proxy secrets, or SOCKS credentials. Logs may state whether a key is set and may identify a proxy only as `server:port (kind)`.

Only the owner and saved Telegram contacts can message the bot. The contact list follows Telegram live and is rebuilt after re-authorization. Outgoing messages are limited to Telegram's 4096-character boundary; longer replies are split into consecutive messages, while empty or attachment-bearing commands are rejected whole.

For QR, phone-code, proxy, and session-at-rest procedures, see [Deployment](DEPLOYMENT.md).
