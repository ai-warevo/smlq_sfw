# Deployment

## Compose services

Four scenarios, each a set of `-f` files that `scripts/compose.py` assembles behind the `local-docker-*`, `local-wiremock-*` and `prod-*` targets:

| Scenario | Files | What it is | Reached by |
|---|---|---|---|
| `base` | `docker/compose.yml` | The whole service graph: the release image, every profiled server, the networks and volumes. The other three are built on it | nothing starts it; `make ci-docker-check` renders it |
| `local` | + `docker/compose.local.yml` | The development container — `dev` build, the source tree mounted, `bash`; the bot is started from that shell, not by the target — plus the loopback ports a host-run bot needs | `make local-docker-*` |
| `local-wiremock` | + `docker/compose.local-wiremock.yml` | `local` plus the WireMock double, published on `127.0.0.1:8080`. The double is defined in this file and nowhere else, so no other scenario can start it | `make local-wiremock-up`; `COMPOSE_LLM=integration` selects it from any `local-docker-*` target |
| `prod` | + `docker/compose.prod.yml` | The bot as it runs: read-only rootfs, `restart: always`, the persistent volumes. The double is refused here | `make prod-*` |

`smlq_sfw` carries no `depends_on` in `compose.yml` on purpose: Compose would start the named service to satisfy the dependency even under no profile, and the bot must still run without one. Each server's dependency therefore lives in a technical fragment, `docker/profiles/llm-<cpu|gpu|integration>.yml`, which `COMPOSE_LLM=<profile>` adds beside the scenario. One file per server, because Compose cannot choose one `depends_on` key from a variable — which is why the fragments are not a scenario and are never passed by hand. Services not called by application code stay behind profiles. `make ci-docker-check` renders every reachable combination (ten) and fails on an unpinned image, a `depends_on` outside its fragment, or a scenario that adds or removes a service — the prose rules here, verified by CI on every pull request. The `--project-directory` the script passes is what keeps the root-relative paths inside the files (`./config.json`, `./data`, `./tools/wiremock`) valid, so the raw form is rarely needed.

Every target takes the same inputs: `COMPOSE_LLM=<cpu|gpu|integration>`, `COMPOSE_OBS=1`, `COMPOSE_GPU=1`, `COMPOSE_SERVICE=<name>` ([DEVELOPMENT § Build loop](DEVELOPMENT.md#build-loop)).

### Starting the bot with a model server

The bot runs in Compose under the `prod` scenario:

```bash
make prod-up                        # the bot alone
make prod-up COMPOSE_LLM=cpu        # the bot waits for llama-server-cpu to be healthy
make prod-up COMPOSE_LLM=gpu        # same, for llama-server-gpu
```

Without `COMPOSE_LLM=` the bot starts at once and its first replies are the fallback text until the server is up — the client retries a connect failure twice, then answers with the fallback; with it, Compose orders the start. `llm.endpoint` in `config.json` must name the server the profile starts — the CPU and GPU servers have two names, so one `config.json` cannot address both; the double is the exception, reached by `llm.use_mock: true` with `endpoint` left alone ([Configuration](CONFIGURATION.md#keys)). `make prod-down` stops every service of every profile (a plain `docker compose down` leaves the profiled servers running); `make prod-logs [COMPOSE_SERVICE=<name>]` follows a container's logs; `make prod-shell` opens a bash in the bot container. The WireMock double is local only: `COMPOSE_LLM=integration` is refused under `prod-*` with exit 2, and under `local-docker-*` it starts the [development container](#development-and-production-compose) beside the double ([Test double](#test-double-for-http-services)).

### One service alone, for running the bot on the host

`make local-docker-llm` starts only the model server — `COMPOSE_GPU=1` for the CUDA image, the CPU one by default — and `make local-wiremock-up` only the WireMock double. Nothing else is started: Compose enables a named service's profile by itself, so neither the bot nor the other profiled services come up. This is the setup for driving `dist/<preset>/bin/smlq_sfw` from the host against a container:

```bash
make local-wiremock-up                    # http-mock on 127.0.0.1:8080; the local-wiremock scenario is what publishes it
make local-run PRESET=gcc-15-debug        # with "llm": {"use_mock": true} and "http_mock": {"endpoint": "http://127.0.0.1:8080"} in config.json
curl -s http://127.0.0.1:8080/__admin/requests   # what the bot sent

make local-docker-llm COMPOSE_GPU=1       # the GPU server, published on 127.0.0.1:6969
```

`local-docker-llm` always runs under the `local` scenario, which publishes the server on `127.0.0.1:6969`; a host-run bot sets `llm.endpoint` to `http://127.0.0.1:6969`. Both servers map the same host port, so start one at a time; `make local-docker-down` stops them.

Both servers read the GGUFs from the `models` volume, and `make local-docker-models` loads them there from `./data/llm` — through the Docker API (`tar | docker run -i`), not a bind, because a bind is resolved by the **daemon**, which cannot see a checkout on a network share.

### Profiles

- `cpu` starts `llama-server-cpu` from `ghcr.io/ggml-org/llama.cpp:server-v1.1.1`.
- `gpu` starts `llama-server-gpu` from `ghcr.io/ggml-org/llama.cpp:server-cuda-v1.1.1` with the NVIDIA runtime.
- `comfyui` starts ComfyUI.
- `tts` starts Piper.
- `integration` starts `http-mock`, the WireMock test double ([Test double for HTTP services](#test-double-for-http-services)).
- `observability` starts `prometheus` and `grafana`, dashboards over the bot's `/metrics` ([Observability profile](#observability-profile)).

The CPU and GPU llama.cpp services both listen on port `6969` and load Gemma 3 12B at `/models/gemma-3-12b-it-abliterated.q4_k_m.gguf` with its projector at `/models/mmproj-mlabonne_gemma-3-12b-it-abliterated-f16.gguf`. `--alias` fixes the model id clients send to `gemma-3-12b-it-abliterated` (without it the server advertises the mount path), and `--chat-template-file /models/gemma-chat-template.jinja` applies `docker/gemma-chat-template.jinja`: Gemma's stock template, except that two adjacent messages of the same role — a tool result sent as a second `user`, as agentic clients do — join one turn instead of failing the request with `400 Conversation roles must alternate`. `make local-docker-models` sends that file to the volume with the GGUFs; resend it after editing it and restart the servers. Verify a template change with `/apply-template` before shipping it. They remain separate because Compose merges profiles by appending; one service name would belong to both profiles. The GGUF files are not bundled in the image, and no flavour mounts `./data/llm`: every profile reads the `models` volume, which `make local-docker-models` fills once per host from `./data/llm` and `docker/` — both GGUFs and the chat template the servers require. It prints the GGUF hashes; verify them against the ones you trust before the first `make local-docker-llm`:

```bash
sha256sum data/llm/*.gguf   # the source of truth
make local-docker-models      # prints the same hashes, read back from the volume
```

The current SHA-256 values are `4958a5dfc41390e319418e7e6c317bc74d4fe9c3089ed8880394ed3a051292f6` (model) and `30c02d056410848227001830866e0a269fcc28aaf8ca971bded494003de9f5a5` (projector). Recompute and review them whenever replacing either file. Model files are changed only through an explicit deployment — no hot swap inside the process. The CPU and GPU server profiles use an 8,192-token context. GPU layer placement is llama.cpp's default — every layer offloaded — and it fits: measured on an RTX 4080 (16 GB) with `server-cuda-v1.1.1`, all 49 layers plus the vision projector go to CUDA0 (a 6.96 GB model buffer, 4.6 + 1.4 GB of KV cache, ~0.2 GB of compute), and the card's ~1.2 GB of host overhead still leaves the full 8,192-token context in 4 slots. The server reports the placement at verbosity 4 (`-lv 4`): `load_tensors: offloaded 49/49 layers to GPU`. A card with less memory than that would see llama.cpp shrink the context to fit, silently at the default verbosity — check the `-lv 4` line above when the hardware changes.

ComfyUI uses `ghcr.io/ai-dock/comfyui:latest-cuda`, pinned by digest because upstream publishes no version tags. It listens on `http://comfyui:8188` inside Compose and `http://127.0.0.1:8188` on the host. Its HTTP API includes `POST /prompt`, `GET /history/{prompt_id}`, and `GET /view`. `/workspace` persists in `comfyui-shared` (or `./ComfyUI-Shared` under `local`), and models must be added to that workspace. The API is unauthenticated on the Compose network; host binding is loopback-only.

Piper uses `rhasspy/wyoming-piper:2.5.5`, starts with `ru_RU-dmitri-medium`, and serves Wyoming TCP on `tts:10200`. Voice data persists in `piper-data`. Piper is not an HTTP service and no application code uses it yet; the future TTS feature will either speak Wyoming directly or add an adapter.

Every image is pinned by version tag or digest, and the bot image tag follows `VERSION` in the release commit — `make ci-docker-check` fails a file that breaks either rule. Override `services.smlq_sfw.image` in a local override file to run another release.

### Observability profile

```bash
# 1. config.json: "metrics_bind": "0.0.0.0:9090" — the default 127.0.0.1 is unreachable from another container
make prod-up COMPOSE_OBS=1                        # the bot + Prometheus + Grafana
make prod-up COMPOSE_OBS=1 COMPOSE_LLM=cpu        # beside the model server
```

Open <http://127.0.0.1:3000/>: Grafana's home page **is** the dashboard — no login (anonymous Viewer, so the UI cannot save over the file), no data source to add, no dashboard to import. `prometheus` scrapes `http://smlq_sfw:9090/metrics` every 5 s and keeps 15 days in the `prometheus-data` volume; `grafana` is provisioned from `tools/grafana/` on every start and keeps no state of its own. Prometheus is capped at 256 MB and Grafana at 384 MB, half a CPU each; measured idle: Prometheus **~35 MB**, Grafana **~220 MB** with **~0.5 % CPU** each (Grafana 13 runs its datasource backends inside the process — a cold start takes some 20 s before the page answers, and under a refreshing dashboard it peaked at 256 MB, which is why its limit is not the bot's). The dashboard refreshes every 5 s:

| Panel | Reads | What it tells you |
|---|---|---|
| Metrics endpoint | `up{job="smlq_sfw"}` | `DOWN` until step 1 is done, or while the bot is not running |
| Telegram session / connection | `tg_health_authorized`, `tg_health_connected` | `Authorized` after the login; `Connected` only once TDLib reports `connectionStateReady` — the same two gauges as the container health check |
| Uptime | `tg_health_uptime_seconds` | Seconds since the process started; resets on every restart |
| Since last message received / LLM ok | the `*_timestamp_seconds` gauges as `time() − gauge` | `never` before the first event |
| Messages received /s, sent /s | `tg_messages_received_total`, `tg_messages_sent_total` by `status` | `filtered` = refused by the inbound filter; **`dropped` = the outbound token bucket (`outbound_rate`) ran dry or the session was unauthorized — the rate-limit signal**; `error` = Telegram rejected the send |
| Message processing time | `tg_message_processing_seconds` p50/p95/p99 | Received → reply published, the presence pause included |
| LLM requests /s | `llm_requests_total` by `status` | **`rate_limited` = HTTP 429 from the model server**; `unavailable`, `timeout`, `invalid_response` are the other failure codes |
| LLM generation latency | `llm_generation_latency_seconds` p50/p95/p99 | One completion, retries included, to the 45 s deadline |
| LLM failure ratio | share of `llm_requests_total{status!="ok"}` over 5 m | A fallback reply is a sent `ok` **and** a failed completion; the sent counter alone cannot show it |

Change the dashboard by editing `tools/grafana/dashboards/smlq_sfw.json`: Grafana polls the file every 30 s, so a save is live without a restart. The scrape config is `tools/prometheus/prometheus.yml` and needs `docker compose restart prometheus`. Grafana listens on `127.0.0.1:3000` **only** and runs as anonymous Viewer: the dashboards are read-only in the UI, and publishing the port wider still needs an auth provider first (`GF_AUTH_*`, [Grafana › Configure security](https://grafana.com/docs/grafana/latest/setup-grafana/configure-security/)). The matching `down` stops both, like every profiled service. A bot run on the host (`make local-run`) is not scraped: the one target is the Compose service name.

### Test double for HTTP services

```bash
make local-wiremock-up                             # the double alone, published on the loopback port for curl
make local-docker-up COMPOSE_LLM=integration       # the development container beside the double, waiting for its health check
make local-docker-config COMPOSE_LLM=integration   # the merged model, without starting anything
curl -s http://127.0.0.1:8080/__admin/mappings | head
```

`http-mock` runs `wiremock/wiremock:3.13.2` with no model, GPU or ComfyUI. It is reachable on the Compose network at `http://http-mock:8080`; the `local-wiremock` files publish it on `127.0.0.1:8080` so the mappings can be curled from the host. The bot always connects to the service name: set `llm.use_mock` to `true` and start the development container with `make local-docker-up COMPOSE_LLM=integration` — the `local-wiremock` scenario — so the container waits for the double's health check, then start the bot from `make local-docker-shell`. That is the whole switch: `llm.endpoint` keeps naming the real server (`http://llama-server-cpu:6969` or `http://llama-server-gpu:6969`, each started with its own `make prod-up COMPOSE_LLM=cpu` or `COMPOSE_LLM=gpu`), so going back to a model is `use_mock: false` and nothing else. The bot logs a `Warn` at start while the double is in play. A bot run on the host sets `http_mock.endpoint` to `http://127.0.0.1:8080` instead.

Mappings live in `tools/wiremock/mappings/` and bodies in `tools/wiremock/__files/`, both mounted read-only, and are loaded at start — restart the service after editing one. A chat case is selected by a marker in the **last `user` message** of the request, never by a header, so the same path a Telegram message takes drives every case; a marker that appears only in earlier context does not match. Markers are a test input and never enter `config.json`.

| Marker in the last user message | Response | What it exercises |
|---|---|---|
| *(none)* | `200`, `finish_reason: "stop"`, a valid `{reply, actions}` in `message.content` | the happy path |
| `LLM_TEST_UNAVAILABLE` | connection reset | connect failure (`llm_unavailable`) |
| `LLM_TEST_500` | `500` on every call | both retries, then the fallback reply; `curl http://127.0.0.1:8080/__admin/requests` shows three attempts |
| `LLM_TEST_429` | `429` with `Retry-After: 1` | the rate-limited path |
| `LLM_TEST_TIMEOUT` | `200` after 50 s | the 45-second total deadline (`llm_timeout`); each run waits the deadline |
| `LLM_TEST_MALFORMED` | `200`, truncated JSON body | a parse failure (`llm_invalid_response`) |
| `LLM_TEST_EMPTY` | `200`, `finish_reason: "length"`, empty `content` | empty output (`llm_invalid_response`) |

`POST /v1/embeddings` always answers with the deterministic 768-dimension vector in `__files/llm/embeddings-success.json`, for the Beta 1 `embed` seam. The success and empty envelopes were captured from a live llama.cpp server: `content` is pretty-printed JSON with a leading newline, the model emits `actions: []` for no action, `reasoning_content` is filled while `content` stays empty when `max_tokens` runs out mid-thought, and the server answers `200` either way — so `finish_reason` is what tells a complete reply from a cut one. `__files/t2i` and `__files/tts` hold response bodies for the image and voice features and get their mappings with the phase that calls them ([RC 1](../todo/mvp_rc1.md)).

## Development and production Compose

The `local` scenario (`docker/compose.local.yml`, `make local-docker-up`) builds `docker/Dockerfile` with the `dev` target, mounts the source tree, build directory, local state, and ccache, and starts an interactive `bash` container. The bot is started from that shell (`make local-docker-shell`), never by the target; `make prod-up` is the one that runs it. The scenario publishes metrics on loopback when `metrics_bind` is set to `0.0.0.0:9090`, and the model servers and Piper on loopback for a bot run on the host. The bot started from that shell with the same `metrics_bind` is scraped by the [observability profile](#observability-profile) like any other. `COMPOSE_LLM=integration` swaps the scenario for `local-wiremock`, which adds the double.

The `prod` scenario (`docker/compose.prod.yml`, `make prod-up`) makes the bot read-only except for `/tmp`, `/var/run`, and the mounted state volumes. It uses `restart: always` for the bot and persistent volumes for state, models, ComfyUI workspace, and Piper data.

The production image (`docker/Dockerfile.prod`, pushed as `ghcr.io/ai-warevo/smlq_sfw:<version>` and `:latest` — the version tag is the immutable one, `latest` moves with every release) sets no `TZ`: the time zone comes from the environment, `compose.yml` sets it, and a container without it runs in UTC. It installs by name the four shared libraries the release binary loads (`libssl3t64`, `zlib1g`, `libstdc++6`, `libzstd1`); the release workflow runs `--version` through the image's entrypoint before pushing, so a library the image lacks fails the release instead of the deployment. Release images carry no provenance or SBOM attestations, to keep GHCR and local registries free of one extra manifest per tag ([ARCHITECTURE § Build and Test](ARCHITECTURE.md#build-and-test)).

The state root is `/var/lib/smlq`, owned by uid 10001 with mode `0700`. Compose mounts `data` there and `db_data` at `/var/lib/smlq/db`. The service always logs to stdout; `logging.file` adds an appended rotating file sink. In production the example puts logs on the state volume. The default relative `smlq_sfw.log` is not writable under the read-only production working directory, so the process warns and stdout remains the log.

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

The LLM is deliberately outside the check. A failed generation degrades to the fallback reply, so an unreachable llama-server is not a reason to restart the bot; `llm_health_last_ok_timestamp_seconds` on `/health` tells an operator since when the model last answered, and `llm_requests_total{status}` on `/metrics` says why it stopped. The [observability profile](#observability-profile) graphs both.

See [Runtime](RUNTIME.md) for endpoint details and [Configuration](CONFIGURATION.md) for `metrics_bind` and secret handling.
