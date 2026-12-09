# Deployment

## Ways to run

One input, `config.json`. The bot runs in one of three places; the LLM is one of two things in Docker — the real llama.cpp server or the WireMock double. `make help` lists every target; the variables are `COMPOSE_LLM=<cpu|gpu|integration>`, `COMPOSE_OBS=1` and `COMPOSE_GPU=1`.

| The bot runs… | …with the real server in Docker | …or with the WireMock double in Docker |
|---|---|---|
| **On the host** — `make local-run PRESET=<preset>` | `make local-docker-models` once per host, then `make local-docker-llm` (`COMPOSE_GPU=1` for CUDA): the reply server on `127.0.0.1:6969` and the embedding server on `127.0.0.1:6970`. `llm.endpoint: http://127.0.0.1:6969`, `llm.embedding_endpoint: http://127.0.0.1:6970` | `make local-wiremock-up`, published on `127.0.0.1:8080`. `llm.use_mock: true`, `http_mock.endpoint: http://127.0.0.1:8080` |
| **In the development container** — `make local-docker-up`, the bot started from `make local-docker-shell` (or `make local-docker-all` for both steps) | `make local-docker-models` once per host, then `make local-docker-up COMPOSE_LLM=cpu` or `gpu`; the container waits for both servers' health checks. `llm.endpoint: http://llama-server-cpu:6969` or `http://llama-server-gpu:6969`, with `llm.embedding_endpoint` following the same suffix | `make local-docker-up COMPOSE_LLM=integration`; the container waits for the double's health check. `llm.use_mock: true`, with `http_mock.endpoint` at its default `http://http-mock:8080` |
| **In the release image** — `make prod-login` once, then `make prod-up` | `make prod-models` once per host, then `make prod-up COMPOSE_LLM=cpu` or `gpu` — the bot runs beside that profile's reply and embedding servers and waits for both health checks. The same `llm.endpoint` / `llm.embedding_endpoint` as the container | not available: `COMPOSE_LLM=integration` exits 2 under `prod-*` — the double never reaches a production graph |

The dashboards fit any cell — `COMPOSE_OBS=1` on the Docker `up`, or `make local-docker-obs` beside a host-run bot: Prometheus scrapes both the Compose service and `host.docker.internal` ([Docker Compose](DOCKER.md#observability-profile)); a container bot needs `"metrics_bind": "0.0.0.0:9090"`, a host-run bot on Docker Desktop is reached on the default loopback bind too. For a host-run bot, `make local-stack` is a cell's targets in one — the server (the double with `COMPOSE_LLM=integration`), the dashboards with `COMPOSE_OBS=1`, then a build and `local-run`; `make local-docker-all` is the container counterpart, the same steps with the bot running inside the development container. The development container mounts the checkout, so its bot and a host-run bot read the same `config.json` and differ only in `llm.endpoint` and `http_mock.endpoint`: switch the value, or point the host bot at a second file with `--config` or `SMLQ_CONFIG_PATH` ([Runtime](RUNTIME.md)). Written up: the host and the development container in [Running locally](LOCAL.md), the release image [below](#starting-the-bot-with-a-model-server), the graph in [Docker Compose](DOCKER.md).

## Starting the bot with a model server

The bot runs in Compose under the `prod` scenario:

```bash
make prod-up                        # the bot alone
make prod-up COMPOSE_LLM=cpu        # the bot waits for llama-server-cpu and llama-embed-cpu
make prod-up COMPOSE_LLM=gpu        # same, for llama-server-gpu and llama-embed-gpu
```

Without `COMPOSE_LLM=` the bot starts at once and its first replies are the fallback text until the server is up — the client retries a connect failure twice, then answers with the fallback; with it, Compose orders the start. `llm.endpoint` and `llm.embedding_endpoint` in `config.json` must name the servers the profile starts — the CPU and GPU servers have two names each, so one `config.json` cannot address both; the double is the exception, reached by `llm.use_mock: true` with `endpoint` left alone ([Configuration](CONFIGURATION.md#keys)). `make prod-down` stops every service of every profile (a plain `docker compose down` leaves the profiled servers running); `make prod-logs [COMPOSE_SERVICE=<name>]` follows a container's logs; `make prod-shell` opens a bash in the bot container; `make prod-config [COMPOSE_LLM=<cpu|gpu>]` renders the merged production model without starting anything, and `make prod-llm [COMPOSE_GPU=1]` starts only the model server. The WireMock double is local only: `COMPOSE_LLM=integration` is refused under `prod-*` with exit 2, and under `local-docker-*` it starts the [development container](LOCAL.md#the-development-container) beside the double ([Test double](LOCAL.md#test-double-for-http-services)).

## First-time login

The session lives in `telegram.tdlib_db_path`, normally the `data` volume, so authentication happens once. The conversation lives in `storage.path`, normally the `db_data` volume; back up both together ([Memory](MEMORY.md#the-database)). The configured `telegram.phone` selects the login mode.

With an empty phone (the default), login is by QR. The bot prints an in-process Unicode QR code and waits for Telegram → Settings → Devices → Link Desktop Device. It also prints the `tg://login?token=…` fallback for terminals or scanners that cannot read the QR. That link is a bearer credential and is never written to logs.

With `telegram.phone` set, Telegram sends a code to the account's apps or SMS and the bot prompts for it. A rejected number is terminal; there is no runtime fallback from phone login to QR. If 2FA is enabled, a password prompt follows without echo. Rejected codes and passwords are retried up to `telegram.auth_max_attempts`; expired codes, rejected TDLib parameters, registration, and unsupported authorization states are not retried.

The service has no interactive stdin. `make prod-login` runs the first login interactively with the service stopped, so two TDLib instances never share the session directory — stop the bot, run the image's entrypoint once with a TTY (`docker compose run --rm --no-deps -it smlq_sfw`), start the service again:

```bash
make prod-login            # production target; it runs the bot entrypoint with a TTY
```

The same three steps by hand:

```bash
docker compose --project-directory . -f docker/compose.yml stop smlq_sfw
docker compose --project-directory . -f docker/compose.yml run --rm --no-deps -it smlq_sfw
docker compose --project-directory . -f docker/compose.yml up -d
```

If a credential cannot be read or attempts are exhausted, the bot logs `channel_auth_fail`, exits with code `2`, and the restart policy starts it again. Run the interactive command and inspect `docker compose logs smlq_sfw`.

## Proxy

Set `telegram.proxy` to a Telegram share link when direct access is blocked:

```json
"proxy": "tg://proxy?server=127.0.0.1&port=1042&secret=dd00112233445566778899aabbccddeeff"
```

MTProto links use `tg://proxy?...` or `https://t.me/proxy?...` with `server`, `port`, and `secret`. SOCKS5 links use `tg://socks?...` or `https://t.me/socks?...` with `server`, `port`, and optional `user`/`pass`. TDLib receives the MTProto secret untouched, including hex and base64url secure forms. A rejected proxy fails startup because the configured route was intended to avoid the direct path. Secrets and SOCKS credentials are never logged.

The setting is authoritative: a start without a link disables a proxy remembered in the TDLib session. In a container, `127.0.0.1` means the container itself.

## Session at rest

The session directory contains `td.binlog` and the Telegram authorization key. Anyone who can read it can use the account without a code or 2FA.

- **Permissions:** both halves make the leaf owner-only: POSIX sets mode `0700` (and re-modes an existing directory open to group or others), Windows replaces its DACL with a protected one that grants the owner full access and nobody else anything. A start that cannot write that protection fails instead of continuing.
- **Encryption:** `telegram.tdlib_db_key` is hex-decoded and sent to TDLib as `database_encryption_key`. Use `openssl rand -hex 32` for a random key. Without one, TDLib uses its published fixed default and startup warns that file permissions are the remaining protection.

TDLib never re-keys a session. Starting a directory with another key, or switching between a key and the default, fails with exit `2`. To migrate, move the directory aside, start again, authenticate, and remove the old directory only after verifying the new session.

## Health check

The Compose health check requires both `tg_health_authorized 1` and `tg_health_connected 1`. QR login has a 300-second start period. An authorized cached session can still be unable to receive messages when Telegram is blocked, so authorization alone is not enough. The connected gauge turns on only after TDLib reports `connectionStateReady`.

The LLM is deliberately outside the check. A failed generation degrades to the fallback reply, so an unreachable llama-server is not a reason to restart the bot; `llm_health_last_ok_timestamp_seconds` on `/health` tells an operator since when the model last answered, and `llm_requests_total{status}` on `/metrics` says why it stopped. The embedding server is outside it for the same reason at one remove: an unreachable embedding server costs the older excerpts and nothing else, and `embedding_requests_total{status}` shows it. The [observability profile](DOCKER.md#observability-profile) graphs both.

That endpoint is unauthenticated: any client that reaches `metrics_bind` can read both pages. The default bind is loopback for that reason, and a non-loopback one (`0.0.0.0:9090`, which is what the Compose `observability` profile needs to scrape a container) must sit on a network nothing untrusted shares. The server runs a fixed pool of worker threads and applies a request deadline, so a few slow or half-open scrapes cannot starve `/health` — [health endpoint](RUNTIME.md#health-endpoint) is the scrape a deployment check depends on.

See [Runtime](RUNTIME.md) for endpoint details and [Configuration](CONFIGURATION.md) for `metrics_bind` and secret handling.
