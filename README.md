# ❤️ aw::smlq_sfw

> **Virtual Wife** — an AI character (Samantha Lambarquni) that communicates like a human, generates photos, remembers context, and takes initiative. Trigger word: `smlq_sfw`.

[![C++23](https://img.shields.io/badge/C%2B%2B-23-00599C.svg)](https://cppreference.com)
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
- **Telegram:** TDLib (userbot, QR or phone-code auth)
- **LLM:** Qwen3-VL-8B via llama.cpp (port 6969)
- **Photos:** ComfyUI (Flux 2 Klein, Krea2)
- **Memory:** SQLite (future: PostgreSQL)
- **Containerization:** Docker

### External service containers

`docker compose up` starts the bot alone. Alpha 1 makes no HTTP call, so `smlq_sfw` declares no `depends_on`, and every service no code calls yet sits behind a profile: `--profile cpu` or `--profile gpu` for the llama.cpp server, `--profile comfyui`, `--profile tts`. The feature that first calls a service adds the dependency together with its client. Every image is pinned — by version tag, or by digest where upstream publishes none — and the bot's own tag is the release `VERSION` names, bumped with it (override `services.smlq_sfw.image` in a local override file to run another release).

Compose uses published upstream images:

- **llama.cpp:** `ghcr.io/ggml-org/llama.cpp:server-v1.1.1` as `llama-server-cpu` (profile `cpu`) and `ghcr.io/ggml-org/llama.cpp:server-cuda-v1.1.1` as `llama-server-gpu` (profile `gpu`, NVIDIA runtime); both listen on `6969` with `--model /models/qwen3-vl-8b.gguf`. They are two services rather than one with two profiles because Compose merges `profiles` by appending, so a shared name would belong to both. The GGUF file comes from the `models` volume (`smlq_models`), which no image bundles: `docker run --rm -v smlq_models:/m -v "$PWD":/src:ro alpine cp /src/qwen3-vl-8b.gguf /m/`
- **ComfyUI:** `ghcr.io/ai-dock/comfyui:latest-cuda`, pinned by digest in `compose.yml` because upstream publishes no version tags (and its repository has been idle since November 2024); profile `comfyui`. Available to the bot at `http://comfyui:8188` and on the host at `http://127.0.0.1:8188`. The image serves ComfyUI's HTTP API, including `POST /prompt`, `GET /history/{prompt_id}`, and `GET /view`. Its `/workspace` is persisted in `comfyui-shared` (or `./ComfyUI-Shared` in the dev override); models are not bundled in the image, so add the required model files to the workspace. The API is unauthenticated on the Compose network; host binding is restricted to loopback.
- **Piper:** `rhasspy/wyoming-piper:2.5.5` (profile `tts`), available to clients on the Compose network at `tts:10200` using the Wyoming TCP protocol. The service starts with the `ru_RU-dmitri-medium` voice and stores downloaded voice data in `piper-data`. Change the voice in `compose.yml` if needed.

The Piper container is a Wyoming TCP service, not an HTTP service, and no application code talks to it yet: the TTS client and its settings arrive together with the feature that uses them, and will either speak Wyoming directly or sit behind an HTTP-to-Wyoming adapter.

## Configuration

All settings live in `config.json` (copy `config.json.example`). Environment variables and `.env` are not used. In compose the file is mounted read-only at `/app/config.json`; it contains secrets, so it is git-ignored and excluded from the Docker image.

| Key | Description |
|---|---|
| `telegram.api_id`, `telegram.api_hash` | Telegram API credentials from [my.telegram.org](https://my.telegram.org/apps) (required) |
| `telegram.phone` | The account's number in international form (`+15551234567`), to log in by the code Telegram sends to it instead of by QR. Default empty, which is QR login. Never logged. See [First-time login](#first-time-login) |
| `telegram.husband_user_id` | Owner user ID (full access, including NSFW via ComfyUI); required, must be > 0 |
| `telegram.tdlib_db_path` | TDLib session directory. Created with mode `0700`; one already open to group or others is restricted, with a `Warn` naming it |
| `telegram.tdlib_db_key` | Hex-encoded key TDLib encrypts the session database with — make one with `openssl rand -hex 32` (default empty, which leaves the session protected by the file mode alone and logs a `Warn` at start). At least 16 bytes (32 hex characters); anything that is not even-length hex is rejected by name, without echoing the key. See [Session at rest](#session-at-rest) |
| `telegram.auth_max_attempts` | How many times a rejected login code or 2FA password may be entered before the channel fails (default `3`) |
| `telegram.connect_timeout_sec` | Length of one connect window: seconds the transport may stay short of `ready` before that window expires (default `60`). TDLib reconnects on its own, so an expired window simply opens another; a short blip costs one window, nothing more |
| `telegram.connect_attempts` | How many connect windows are tolerated before the failure is terminal (default `5`, i.e. 5 minutes in total). Each expired window is a `Warn`; the last is `Critical` with exit 2. Reaching `ready` resets the count, so a link that drops after working gets the full budget again |
| `telegram.receive_failure_limit` | How many receive iterations in a row may throw — a handler, or the bus refusing the event — before the channel fails (default `3`). Each is an `Error` naming the code (`bus_publish_fail`), the request and object ids and the streak; a response handled cleanly starts the streak over, an idle receive does not. The last is `Critical` with exit 2 |
| `telegram.proxy` | A Telegram proxy share link — `tg://proxy?server=…&port=…&secret=…` (MTProto), `tg://socks?server=…&port=…` with optional `user=`/`pass=` (SOCKS5), or the same under `https://t.me/` — through which TDLib reaches Telegram (default empty: a direct connection). See [Proxy](#proxy) |
| `telegram.contact_rate`, `husband_rate` | Token buckets `{burst, refill_per_sec}` for inbound messages per contact and per the husband (default `3`/`1/3`, `20`/`2`: a contact gets three at once, then one every 3 seconds) |
| `telegram.message_rate` | Per-chat token bucket for outgoing `sendMessage` requests (default `burst=2`, `refill_per_sec=1/3`: two replies at once, then one every 3 s) |
| `telegram.outbound_rate` | Process-wide token bucket every throttled outbound TDLib request shares — messages, typing, read receipts (default `burst=20`, `refill_per_sec=1/3`, i.e. 20 a minute). A TDLib `429` pauses all of them for the stated retry-after (30 s when none is given); nothing is retried |
| `logging.level` | TRACE, DEBUG, INFO (default), WARN, ERROR, CRITICAL — in any letter case (`debug`, `Debug`); anything else is rejected by name, never silently run as INFO |
| `logging.file` | The log file: appended to on every start and rotated when it reaches `logging.max_size_mb` (default `smlq_sfw.log`, relative to the working directory; empty logs to stdout only). A missing parent directory is created; a file that cannot be opened is a `Warn`, and the process logs to stdout only |
| `logging.max_size_mb`, `logging.max_files` | Rotation: at the size (default `16` MiB) the file becomes `smlq_sfw.1.log`, then `.2.log`, and so on, keeping `logging.max_files` rotated files (default `3`: at most 64 MiB on disk) |
| `telemetry_enabled` | Serve `/metrics` and `/health` (default `true`); `false` also fails the container health check |
| `metrics_bind` | `host:port` of the HTTP endpoint (default `127.0.0.1:9090`); an unusable address aborts startup |

Omitted keys keep built-in defaults, and `config.json.example` carries exactly those defaults (a test pins the two together). Any other key is rejected as `unknown key '<path>'`: a typo never silently takes a default, and a setting this build does not read — the `llm`, `tts`, `image` and `storage` sections of an earlier build included, which no Alpha 1 code consumes — fails the start by name until the feature that uses it lands with its own keys. `telegram.api_id` must be > 0, `telegram.api_hash` exactly 32 hexadecimal characters, a non-empty `telegram.phone` `+` followed by 5 to 15 digits, `telegram.husband_user_id` > 0 and `telegram.tdlib_db_path` non-empty; the placeholders in `config.json.example` are rejected on purpose, so fill them in before starting. A missing `./config.json` aborts startup the same way, because the built-in defaults carry no credentials. A `metrics_bind` that is not `host:port` with port 1-65535 is rejected while telemetry is enabled. Invalid JSON, wrong types, or out-of-range values (`burst <= 0`, `refill_per_sec <= 0`, `auth_max_attempts <= 0`, `receive_failure_limit <= 0`, `logging.max_size_mb <= 0`, `logging.max_files <= 0`, unknown `logging.level`) abort startup. Each rate limit must give both `burst` and `refill_per_sec`. A `telegram.proxy` that is not a share link with `server=` and `port=` (port 1-65535; `secret=` for MTProto) is rejected by name, without echoing the link. A `telegram.tdlib_db_key` that is not even-length hex, or is under 16 bytes, is rejected by name, without echoing the key; so is a `telegram.phone` of another shape (no spaces or dashes: the number is sent to Telegram as written). The config path is `--config <path>`, else `SMLQ_CONFIG_PATH`, else `./config.json`. The example uses container paths (`/var/lib/smlq/...`); change them for local runs. `telegram.tdlib_db_path` defaults to the example's `/var/lib/smlq/tdlib_db`, so a container that omits the key keeps its session on the state volume.

The container's state root is `/var/lib/smlq`, created in the image for uid 10001 with mode `0700`: compose mounts the `data` volume there and `db_data` on `/var/lib/smlq/db`, and a fresh named volume takes the image's directory, so both are writable by the service. The process always logs to stdout, and `logging.file` adds a file sink. The example puts the file on the state volume, so a container that restarts — a crash, `restart: always` — appends to the previous run's last records instead of erasing them; an omitted key's default `smlq_sfw.log` lies in the working directory, which under `compose.prod.yml` (`read_only: true`) is not writable, so there it is a `Warn` and `docker compose logs smlq_sfw` is the log. Every record carries the thread id; records at `Warn` and above are written through at once, the rest once a second, so a crash costs at most a second of `Trace`.

Access control: only the husband (`telegram.husband_user_id`) and saved Telegram contacts can message the bot. Everyone else is silently blocked. The list follows Telegram live — a contact removed on the phone loses access without a restart, a contact added gains it — and is rebuilt from scratch whenever the session re-authorises.

Outgoing text: the channel is the one place that knows Telegram's limit of 4096 characters per message. A longer reply — the echo of a message at the limit, for instance — goes out as consecutive messages, the first of them the reply, each cut on a character boundary and each drawing on `telegram.message_rate` like any message. A command with empty text or with attachments is rejected whole, with an `Error` line naming the trace, the chat and `channel_send_fail`; it is never sent in part.

## Proxy

Where Telegram is blocked, paste the proxy's share link into `telegram.proxy`:

```json
"proxy": "tg://proxy?server=127.0.0.1&port=1042&secret=dd00112233445566778899aabbccddeeff"
```

Telegram apps produce these links under Settings → Data and Storage → Proxy settings (add the proxy, then share or copy its link). MTProto proxies come as `tg://proxy?…` or `https://t.me/proxy?…` with `server`, `port` and `secret`; SOCKS5 as `tg://socks?…` or `https://t.me/socks?…` with `server`, `port` and optional `user`/`pass`. The secret is passed to TDLib untouched — it accepts hex or base64url, including the `dd`/`ee`-prefixed secure forms — and a secret TDLib refuses fails startup with TDLib's message, because the direct route is what the proxy was configured to avoid. The secret and the SOCKS5 credentials are never logged; the log names the proxy as `server:port (kind)`.

The setting is the single source of truth: TDLib remembers the enabled proxy in the session directory, so a start without a link disables whatever an earlier one left behind. In a container, `127.0.0.1` is the container itself — give an address the bot can reach from where it runs.

## First-time login

The session lives in `telegram.tdlib_db_path` (the `data` volume in compose), so authentication happens once. Which login runs is decided by `telegram.phone`.

Left empty (the default), login is by QR: the bot prints a QR code to the terminal and waits, up to the 300 s health-check start period, for you to scan it with Telegram — Settings → Devices → Link Desktop Device. The QR is drawn in-process with Unicode half blocks (no external tool; it needs a font that can show `█ ▀ ▄`, which every mainstream terminal has), and the `tg://login?token=…` link is printed under it as the fallback for a terminal or a scanner that will not read it. The link is a bearer credential — whoever opens it first is the account the bot runs as — so it is never written to the log; the log only says `auth — QR ready`.

Set to the account's number (`+15551234567`), login is by code instead: the bot sends the number to Telegram, Telegram sends a login code to the account's Telegram apps or by SMS, and the bot prompts `[AUTH] Enter SMS/Telegram code:` on the terminal. That path needs neither a terminal that can show the QR nor a second device with a camera: the code is read off the phone the account is already on and typed in, which suits an SSH session. The number is never logged either; the log only says `auth — wait_phone_number, logging in with telegram.phone`. A number Telegram rejects is terminal with `telegram.phone` named; there is no fallback from one login to the other.

In both cases, if the account has 2FA, a password prompt follows; it reads a whole line without echoing it. A rejected code or password is asked again, up to `telegram.auth_max_attempts` times; an expired code, a rejected `setTdlibParameters` or an authorization state this build cannot satisfy (login by e-mail code, registration) is not retried.

The service itself runs without a TTY or stdin, so it can complete a first login only when nothing has to be typed: a QR that needs no 2FA password. A phone-code login always has a code to type. Do the first login interactively instead, whichever login is configured, with the service stopped so two TDLib instances never share the session directory:

```bash
docker compose stop smlq_sfw
docker compose run --rm --no-deps -it smlq_sfw   # scan the QR, or type the code Telegram sent when telegram.phone is set; the 2FA password if asked; Ctrl+C at "auth — ready"
docker compose up -d
```

If the service ever needs a credential it cannot read — no stdin, EOF, or an empty answer — or the attempt limit is reached, it logs `channel_auth_fail` at `Error`, exits with code `2` and is restarted by `restart: unless-stopped`. That loop is the signal to run the interactive login above; `docker compose logs smlq_sfw` shows the auth state. Neither the number, the code nor the password is ever logged.

### Session at rest

The session directory (`telegram.tdlib_db_path`, the `data` volume in compose) holds `td.binlog`, and with it the account's authorisation key: whoever can read it is the account, with no code and no 2FA. Two things keep it to the service.

- **Permissions.** The channel creates the directory with mode `0700`; finding it already open to group or others, it restricts the directory and logs a `Warn` naming it. On Windows the directory inherits its parent's ACL — the restriction is not implemented on that half.
- **Encryption.** `telegram.tdlib_db_key` reaches TDLib as `database_encryption_key`, hex-decoded to bytes; `openssl rand -hex 32` prints a good one. TDLib stretches a database key with two PBKDF2 rounds only, so it has to be random rather than a passphrase, which is why the setting is hex. Without a key TDLib still encrypts — with a fixed string published in its source — so the file mode is the only protection, and the start says so with a `Warn`. The key is never logged.

TDLib never re-keys a session. Starting against a directory made with another key — or with none, which is TDLib's published default — fails with exit `2` and a message naming the directory and the migration step. To migrate (to add a key to an existing deployment, or to change one), move the directory aside and start again: the QR login runs once more and the new session is written under the new key; the old directory stays readable under the old key until you delete it.

## Command line

| Flag | Effect |
|---|---|
| `--config <path>`, `--config=<path>` | Location of `config.json` (else `SMLQ_CONFIG_PATH`, else `./config.json`) |
| `-v`, `--version` | Print the version and the build metadata below, then exit `0` |
| `-h`, `--help` | Print the usage, then exit `0` |

`--version` and `--help` are answered before the logger, `config.json` or TDLib are touched, so they work in an empty directory and without credentials — that is what CI's `make smoke` runs against the installed `dist/<preset>/bin/smlq_sfw`:

```
smlq_sfw 0.0.9
revision=1a2b3c4
build_type=Debug
compiler=GNU 15.3.0
system=Linux x86_64
```

CMake writes these values into the binary on every build, from `VERSION`, the preset (`build_type`, compiler, OS/arch) and the git checkout: `revision` is `git rev-parse --short HEAD`, with `-dirty` appended while tracked files differ from that commit, and `unknown` without a git checkout (a source export). Nothing depends on the clock or the build host, so two builds of one clean revision print the same. The start-up `Info` record carries the same `version` and `revision`, and Telegram's session list shows that version for this login.

## Exit codes

| Code | Meaning |
|---|---|
| `0` | Requested shutdown (SIGINT/SIGTERM), or `--version` / `--help` |
| `1` | Configuration error, or `metrics_bind` cannot be bound |
| `2` | The Telegram channel terminated on its own (logged out, TDLib closed, credential input unavailable, TDLib rejected `telegram.proxy`, the session directory was made under another `telegram.tdlib_db_key`, `receive_failure_limit` receive iterations failed in a row), or Telegram stayed unreachable for `connect_attempts × connect_timeout_sec` (default 5 min) — the log names the network, or the configured proxy, as the suspect and the remedy |
| `3` | Start-up failure (e.g. unwritable `telegram.tdlib_db_path`) or an unexpected exception; logged at `Critical` |

A non-zero exit lets `restart:` policies and supervisors take over.

## Health and metrics

One mechanism: HTTP on `metrics_bind`.

| Path | Content |
|---|---|
| `/health` | Gauges only: `tg_health_authorized` (1 = Telegram session authorized), `tg_health_connected` (1 = the transport can reach Telegram), `tg_health_uptime_seconds`, `tg_health_last_received_timestamp_seconds`, `tg_health_last_sent_timestamp_seconds` (Unix time, 0 = never) |
| `/metrics` | Everything in `/health` plus `tg_messages_received_total{status="accepted\|filtered"}`, `tg_messages_sent_total{status="ok\|error\|dropped"}` and the histogram `tg_message_processing_seconds` (message received to reply published) |

Labels are fixed enums; chat and user ids are never used. `/health` always answers HTTP 200, so the check inspects the values: `curl -fsS http://127.0.0.1:9090/health | grep -c -x -e 'tg_health_authorized 1' -e 'tg_health_connected 1' | grep -qx 2`. Both gauges are required on purpose: where Telegram is blocked, TDLib reuses the authorised session from disk, answers `getMe` from cache and sits in `connecting` forever — authorized, and unable to receive a single message. `tg_health_connected` turns 1 only once TDLib reports `connectionStateReady`; the channel logs every state change and, if `ready` does not arrive within `telegram.connect_timeout_sec`, fails with exit `2` and the operator action in the message. `compose.yml` and `docker/Dockerfile.prod` run exactly that check (300 s start period for the QR login) and report `unhealthy` while the channel is unauthorized, unreachable, logged out or closed. The check assumes the default port; if you change `metrics_bind`, edit both. To scrape from the host set `"metrics_bind": "0.0.0.0:9090"` and publish the port (`compose.dev.yml` publishes `127.0.0.1:9090`); keep it off public interfaces, the endpoint is unauthenticated.

## Quick Start

Every `make` command takes `PRESET=<preset>`. On Linux use `clang-22-libcxx-debug` (the toolchain CI lints) or `gcc-15-debug`; on Windows use `msvc-debug` (`msvc-release` for a release build). The Makefile's default follows the host — `msvc-debug` on Windows, `clang-22-libcxx-debug` elsewhere — so `PRESET` may be omitted for those; an explicit `PRESET=` is safer in anything you save or share. The presets are in `CMakePresets.json`; Conan's toolchain for each is generated into `build/<preset>/` by `make deps`, which writes no `CMakeUserPresets.json`, so a hand-written one is yours and untouched. `make asan`, `make tsan` and `make coverage` are `gcc-15-*` and Linux only. CI runs the sanitizers on every pull request and on every push to `main`, so a memory or threading defect fails the change that introduces it. Every build compiles with `-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion` (`/W4 /permissive-` on MSVC); in CI a warning fails the build (`SMLQ_WARNINGS_AS_ERRORS`, `OFF` locally).

A Linux host needs CMake 4.3 or newer, the preset's toolchain packages (`clang-22`, `libc++-22-dev`, `libc++abi-22-dev`, `clang-format-22`, `clang-tidy-22`, `lld-22`; `gcc-15` and `gcovr` for the `gcc-15-*` presets) and `gperf`, without which `make ext-deps` stops in TDLib's configure. `docker/Dockerfile` builds a development image with all of them and TDLib built for both toolchains, so `make deps`, the gate and `make coverage` run in it as on a Linux host; `compose.dev.yml` builds it for the `smlq_sfw` service. It pins `ubuntu:26.04` by digest, and the bump command is in the Dockerfile.

```bash
cp config.json.example config.json
make ext-deps PRESET=<preset>
make deps     PRESET=<preset>
make build    PRESET=<preset>
make test     PRESET=<preset>
make smoke    PRESET=<preset>
make run      PRESET=<preset>    # Linux: dist/<preset>/bin/smlq_sfw, Windows: dist\<preset>\bin\smlq_sfw.exe
```

`make build`/`make test` do not re-package dependencies. `make deps` writes `build/<preset>/.deps.stamp` and re-runs automatically when `conan/conanfile.py`, `conan/conan.lock` or the preset's Conan profile change. Re-run `make deps` manually (after `make update-deps`, or by deleting the stamp) when `../tpl` or `../tobus` change, or after `make clean`.

The multi-step targets — `deps`, `lint`, `lock`/`lock-check`, `coverage` and `smoke` — are Python 3 standard-library scripts under `scripts/` (Python is already there: Conan runs on it), started with `python3` on Linux and `python` on Windows; `PYTHON=<executable>` overrides the interpreter.

After changing `conan/conanfile.py`, run `make lock PRESET=gcc-15-debug` and commit the regenerated `conan/conan.lock`; CI runs `make lock-check` on every pull request and fails it while the lock is out of date. The lock pins every ConanCenter recipe, transitive ones included; `aw_tpl`, `aw_tobus` and `tdlib` stay out of it on purpose ([ARCHITECTURE § Build and Test](docs/ARCHITECTURE.md#build-and-test)) — the siblings float on their default branch, and `make install` logs the commit of each that it packaged.

Configuration runs once per preset and is cached in `build/<preset>/.configure.stamp`; Ninja re-runs CMake by itself when a `CMakeLists.txt` changes. `make lint` builds its own tree, `build/clang-22-libcxx-lint`, where clang-tidy runs as part of each compile, so only the sources a change reaches are re-linted.

For day-to-day work use `make quick DOMAIN=<domain> PRESET=<preset>` to build and run one domain's tests, and `make gate PRESET=<preset>` (format, build, all tests, lint) before every commit. Lint runs on the clang-22 toolchain only — CI lints on Linux and the Windows job builds and tests — and a missing tool fails `make lint` instead of skipping, so a container or host without them cannot report "lint passed"; on Windows pass `LINT_SKIP=1` to run the gate without lint, knowing the change is first linted by CI. Run the gate on Linux before pushing.

## License

MIT
