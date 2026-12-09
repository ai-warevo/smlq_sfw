# Running locally

Three ways to run the bot on your own machine: built on the host, in the development container, or on the host against a containerised model server or the WireMock double. The matrix of where the bot runs × what answers the LLM, with the `config.json` each cell needs, is [Deployment § Ways to run](DEPLOYMENT.md#ways-to-run). Toolchains and the build loop: [Development](DEVELOPMENT.md#build-loop). The production deployment: [Deployment](DEPLOYMENT.md).

## From source, on the host

```bash
cp config.json.example config.json             # telegram.api_id and telegram.api_hash
make ext-deps PRESET=clang-22-libcxx-debug     # msvc-debug on Windows
make deps PRESET=clang-22-libcxx-debug         # clones ../tpl and ../tobus beside the checkout if missing
make build PRESET=clang-22-libcxx-debug
make test PRESET=clang-22-libcxx-debug
make smoke PRESET=clang-22-libcxx-debug        # --version and --help, no credentials
make local-run PRESET=clang-22-libcxx-debug    # the bot itself: QR login in the terminal
```

The inner loop, the commit gate and the toolchains: [Development](DEVELOPMENT.md#build-loop). Every setting and the secret policy: [Configuration](CONFIGURATION.md). `make local-run` logs in interactively — QR by default, a code with `telegram.phone` set, both described in [Deployment](DEPLOYMENT.md#first-time-login) — into the directory `telegram.tdlib_db_path` names, and the conversation into `storage.path`; the example's `/var/lib/smlq/...` paths are the container's, so point both somewhere your user can write.

`.env` at the repository root is a legacy leftover from before `config.json` and nothing reads it: delete it rather than fill it in, since a file holding real credentials that no code opens is only a copy to leak. What a local session does need is a `telegram.tdlib_db_key` (`openssl rand -hex 32`, hex in `config.json`): left empty, TDLib encrypts the session under its published default key, so `telegram.tdlib_db_path` contents are readable by whoever gets the directory ([Session at rest](DEPLOYMENT.md#session-at-rest)).

**On Windows** the same six commands with `PRESET=msvc-debug` ([Development](DEVELOPMENT.md#toolchains-and-presets) for the toolchain: MSVC 19.5 with the VS 18 generator, CMake 4.3+, Conan, Python 3, and GNU make — `choco install make`). `make ext-deps` builds TDLib there for the first time and takes a while. The bot ends up as `dist\msvc-debug\bin\smlq_sfw.exe`. CI's Windows job runs `make ext-deps`, `make build` and `make test && make smoke` exactly, so those are known to work from `cmd.exe`; `make local-docker-models` is not, and its recipe is POSIX shell (`ls … || { … }`) — run that one from Git Bash with `sh.exe` on the `PATH`, or load the files by hand as [Profiles](DOCKER.md#profiles) describes.

**With Gemma and the dashboards** — `make local-stack` is the host-run bot with its Docker sidecars in one target: the model server (`COMPOSE_GPU=1` for CUDA, or the WireMock double with `COMPOSE_LLM=integration`), the dashboards with `COMPOSE_OBS=1`, then a build and `local-run`. The GGUFs go into the models volume once per host first:

```bash
make local-docker-models                          # once per host: the GGUFs from ./data/llm into the models volume
make local-stack COMPOSE_GPU=1 COMPOSE_OBS=1      # llama-server-gpu + Prometheus + Grafana from Docker, then the bot
make local-docker-down                            # stops the three containers
```

The model loads for a while after the server starts; until `http://127.0.0.1:6969/health` answers, the bot's first replies are the fallback text. Grafana opens on <http://127.0.0.1:3000/>.

`config.json` then carries `"llm": {"endpoint": "http://127.0.0.1:6969"}` — or `llm.use_mock: true` with `http_mock.endpoint: http://127.0.0.1:8080` for the double. For the dashboards, `metrics_bind` can stay at the default `127.0.0.1:9090` on Docker Desktop — a host-run bot was scraped that way — while a bot in the development container needs `0.0.0.0:9090` (another container scrapes it over `smlq-net`), which serves both. The scrape job `smlq_sfw_host` reaches a host-run bot as `host.docker.internal` ([One service alone](#one-service-alone-for-running-the-bot-on-the-host), [Docker Compose](DOCKER.md#observability-profile)).

## The development container

The `local` scenario is the development container ([Docker Compose](DOCKER.md#development-and-production-compose)): `bash` with the source tree mounted, the bot started from that shell — or by `local-docker-all`, which is the same `up` and then `make local-run` inside the container. Docker with the compose plugin, and the GGUFs in `./data/llm` ([Profiles](DOCKER.md#profiles)); the first start builds the development image.

```bash
make local-docker-models                               # once per host: GGUFs + chat template into the models volume; prints their SHA-256
make local-docker-up COMPOSE_LLM=gpu COMPOSE_OBS=1     # development container + llama-server-gpu + Prometheus + Grafana
make local-docker-shell                                # bash in the container — build and start the bot from here
make local-docker-logs                                 # follow a container's logs; COMPOSE_SERVICE=<name> picks another
make local-docker-down                                 # stops every local service, the WireMock double included
```

`make local-docker-all COMPOSE_LLM=gpu COMPOSE_OBS=1` is those first steps in one: it starts the graph and then runs `make local-run` in the development container, which builds from the mounted tree and `./build` and starts the bot — Ctrl+C stops the bot, `local-docker-down` the containers. The image is built once and never again for a code change: the source, `build/`, `dist/`, `data/` and the ccache volume are mounted, so the container rebuilds only the targets ninja sees as stale. The first build inside it compiles the Conan dependencies for the container's preset (`gcc-15-debug`); the container keeps them in its writable layer, so they survive `docker compose stop` but not `local-docker-down`. A second config for the container goes in as `SMLQ_CONFIG_PATH=config.docker.json`, a path inside the mounted tree.

`COMPOSE_LLM=cpu` picks the CPU server, and the container waits for the server's health check. `llm.endpoint` in `config.json` must name the server you started (`http://llama-server-gpu:6969` or `http://llama-server-cpu:6969`); `COMPOSE_LLM=integration` swaps the scenario for the double ([below](#test-double-for-http-services)). Grafana opens at <http://127.0.0.1:3000/> with `"metrics_bind": "0.0.0.0:9090"` in `config.json` — the dashboard is the home page, and the bot started from the shell is scraped like any other ([Observability profile](DOCKER.md#observability-profile)).

ComfyUI and Piper are in the graph but no bot code calls them yet, so no target enables them; the raw form starts everything:

```bash
docker compose --project-directory . -f docker/compose.yml -f docker/compose.local.yml -f docker/profiles/llm-gpu.yml \
  --profile gpu --profile observability --profile comfyui --profile tts up -d
```

## One service alone, for running the bot on the host

`make local-docker-llm` starts only the model server — `COMPOSE_GPU=1` for the CUDA image, the CPU one by default — and `make local-wiremock-up` only the WireMock double. Nothing else is started: Compose enables a named service's profile by itself, so neither the bot nor the other profiled services come up. This is the setup for driving `dist/<preset>/bin/smlq_sfw` from the host against a container:

```bash
make local-wiremock-up                    # http-mock on 127.0.0.1:8080; the local-wiremock scenario is what publishes it
make local-run PRESET=gcc-15-debug        # with "llm": {"use_mock": true} and "http_mock": {"endpoint": "http://127.0.0.1:8080"} in config.json
curl -s http://127.0.0.1:8080/__admin/requests   # what the bot sent

make local-docker-llm COMPOSE_GPU=1       # the GPU server, published on 127.0.0.1:6969
```

`local-docker-llm` always runs under the `local` scenario, which publishes the reply server on `127.0.0.1:6969` and the embedding server on `127.0.0.1:6970`; a host-run bot sets `llm.endpoint` to `http://127.0.0.1:6969` and `llm.embedding_endpoint` to `http://127.0.0.1:6970`. The CPU and GPU reply servers map the same host port, so start one profile at a time; each target starts both of its servers and `make local-docker-down` stops them.

Both kinds of server read the GGUFs from the `models` volume, and `make local-docker-models` loads them there from `./data/llm` — through the Docker API (`tar | docker run -i`), not a bind, because a bind is resolved by the **daemon**, which cannot see a checkout on a network share. The embedding GGUF is `nomic-embed-text-v1.5.Q8_0.gguf`, supplied by the operator beside the reply model.

## Test double for HTTP services

```bash
make local-wiremock-up                             # the double alone, published on the loopback port for curl
make local-docker-up COMPOSE_LLM=integration       # the development container beside the double, waiting for its health check
make local-docker-config COMPOSE_LLM=integration   # the merged model, without starting anything
curl -s http://127.0.0.1:8080/__admin/mappings | head
```

`http-mock` runs `wiremock/wiremock:3.13.2` with no model, GPU or ComfyUI. It is reachable on the Compose network at `http://http-mock:8080`; the `local-wiremock` files publish it on `127.0.0.1:8080` so the mappings can be curled from the host. The bot always connects to the service name: set `llm.use_mock` to `true` and start the development container with `make local-docker-up COMPOSE_LLM=integration` — the `local-wiremock` scenario — so the container waits for the double's health check, then start the bot from `make local-docker-shell`. That is the whole switch: `llm.endpoint` keeps naming the real server (`http://llama-server-cpu:6969` or `http://llama-server-gpu:6969`, each started with its own `make local-docker-up COMPOSE_LLM=cpu` or `COMPOSE_LLM=gpu`), so going back to a model is `use_mock: false` and nothing else. The bot logs a `Warn` at start while the double is in play. A bot run on the host sets `http_mock.endpoint` to `http://127.0.0.1:8080` instead.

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

`POST /v1/embeddings` always answers with the deterministic 768-dimension vector in `__files/llm/embeddings-success.json`; `llm.use_mock: true` routes the embedding call to the double as well as the completion, so a run against the double stores and searches vectors exactly as a run against the model would. The success and empty envelopes were captured from a live llama.cpp server: `content` is pretty-printed JSON with a leading newline, the model emits `actions: []` for no action, `reasoning_content` is filled while `content` stays empty when `max_tokens` runs out mid-thought, and the server answers `200` either way — so `finish_reason` is what tells a complete reply from a cut one. `__files/t2i` and `__files/tts` hold response bodies for the image and voice features and get their mappings with the phase that calls them ([Photos](../todo/mvp_photos.md) and [Voice](../todo/mvp_voice.md)).
