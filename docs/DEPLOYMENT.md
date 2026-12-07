# Deployment

## Ways to run

One input, `config.json`; four ways to run, each a few `make` targets (`make help` lists them all). The variables are `COMPOSE_LLM=<cpu|gpu|integration>`, `COMPOSE_OBS=1` and `COMPOSE_GPU=1`.

| Way | Commands | Written up in |
|---|---|---|
| From source, on the host | `make deps PRESET=… && make build PRESET=…`; `make test`; `make smoke`; `make local-run` | [Running locally](LOCAL.md#from-source-on-the-host), [Development](DEVELOPMENT.md#build-loop) |
| The development container, beside a model server and the dashboards | `make local-docker-models`; `make local-docker-up COMPOSE_LLM=gpu COMPOSE_OBS=1`; `make local-docker-shell` | [Running locally](LOCAL.md#the-development-container) |
| The release image | `make prod-models`; `make prod-up COMPOSE_LLM=cpu COMPOSE_OBS=1`; `make prod-login` | [below](#starting-the-bot-with-a-model-server), [First-time login](#first-time-login) |
| The bot on the host against a container | `make local-wiremock-up`, or `make local-docker-llm COMPOSE_GPU=1`; then `make local-run` | [Running locally](LOCAL.md#one-service-alone-for-running-the-bot-on-the-host) |

The graph behind every Docker way — scenarios, profiles, external services, the observability dashboards — is [Docker Compose](DOCKER.md).

## Starting the bot with a model server

The bot runs in Compose under the `prod` scenario:

```bash
make prod-up                        # the bot alone
make prod-up COMPOSE_LLM=cpu        # the bot waits for llama-server-cpu to be healthy
make prod-up COMPOSE_LLM=gpu        # same, for llama-server-gpu
```

Without `COMPOSE_LLM=` the bot starts at once and its first replies are the fallback text until the server is up — the client retries a connect failure twice, then answers with the fallback; with it, Compose orders the start. `llm.endpoint` in `config.json` must name the server the profile starts — the CPU and GPU servers have two names, so one `config.json` cannot address both; the double is the exception, reached by `llm.use_mock: true` with `endpoint` left alone ([Configuration](CONFIGURATION.md#keys)). `make prod-down` stops every service of every profile (a plain `docker compose down` leaves the profiled servers running); `make prod-logs [COMPOSE_SERVICE=<name>]` follows a container's logs; `make prod-shell` opens a bash in the bot container. The WireMock double is local only: `COMPOSE_LLM=integration` is refused under `prod-*` with exit 2, and under `local-docker-*` it starts the [development container](LOCAL.md#the-development-container) beside the double ([Test double](LOCAL.md#test-double-for-http-services)).

## First-time login

The session lives in `telegram.tdlib_db_path`, normally the `data` volume, so authentication happens once. The configured `telegram.phone` selects the login mode.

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

- **Permissions:** POSIX creates the directory with mode `0700` and restricts an existing directory open to group or others. Windows inherits the parent ACL; that restriction is not implemented on the Windows half.
- **Encryption:** `telegram.tdlib_db_key` is hex-decoded and sent to TDLib as `database_encryption_key`. Use `openssl rand -hex 32` for a random key. Without one, TDLib uses its published fixed default and startup warns that file permissions are the remaining protection.

TDLib never re-keys a session. Starting a directory with another key, or switching between a key and the default, fails with exit `2`. To migrate, move the directory aside, start again, authenticate, and remove the old directory only after verifying the new session.

## Health check

The Compose health check requires both `tg_health_authorized 1` and `tg_health_connected 1`. QR login has a 300-second start period. An authorized cached session can still be unable to receive messages when Telegram is blocked, so authorization alone is not enough. The connected gauge turns on only after TDLib reports `connectionStateReady`.

The LLM is deliberately outside the check. A failed generation degrades to the fallback reply, so an unreachable llama-server is not a reason to restart the bot; `llm_health_last_ok_timestamp_seconds` on `/health` tells an operator since when the model last answered, and `llm_requests_total{status}` on `/metrics` says why it stopped. The [observability profile](DOCKER.md#observability-profile) graphs both.

See [Runtime](RUNTIME.md) for endpoint details and [Configuration](CONFIGURATION.md) for `metrics_bind` and secret handling.
