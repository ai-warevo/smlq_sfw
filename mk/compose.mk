# Compose: the local development container, the WireMock double for a bot run on the host, and the production
# deployment. Reads PYTHON from the root Makefile. The scenarios and their files: DEPLOYMENT, Compose services.

# ── Compose scenario inputs ──
# Read by the local-docker-*, local-wiremock-* and prod-* targets; CI reads none of them. scripts/compose.py turns
# them into -f files and --profile flags: COMPOSE_LLM=<cpu|gpu|integration> adds that server and makes the bot wait
# for it (integration is the WireMock double, local only); COMPOSE_OBS=1 adds the observability profile (Prometheus +
# Grafana over the bot's /metrics) beside either of those; COMPOSE_GPU=1 picks the CUDA server for the llm targets;
# COMPOSE_SERVICE is the container logs/shell/login act on.
COMPOSE_LLM        ?=
COMPOSE_OBS        ?=
COMPOSE_SERVICE    ?= smlq_sfw
COMPOSE_GPU        ?=
# The `name:` of docker/compose.yml; its volumes are <project>_<name>, which local-docker-models mounts by hand.
COMPOSE_PROJECT    ?= smlq
COMPOSE_MODELS_SRC ?= data/llm
LOCAL_COMPOSE = $(PYTHON) scripts/compose.py run --scenario=local --llm=$(COMPOSE_LLM) $(if $(COMPOSE_OBS),--obs)
PROD_COMPOSE = $(PYTHON) scripts/compose.py run --scenario=prod --llm=$(COMPOSE_LLM) $(if $(COMPOSE_OBS),--obs)

.PHONY: local-docker-up local-docker-down local-docker-logs local-docker-shell local-docker-config local-docker-llm \
        local-docker-models local-wiremock-up prod-up prod-down prod-logs prod-shell prod-login prod-config prod-llm \
        prod-models

# ── Local Compose ──
# The `local` scenario is the development container (docker/compose.local.yml): dev build, the source tree mounted,
# bash. The bot is started from that shell, not by these targets; `prod-up` is the one that runs it in Compose.
# make local-docker-up
# make local-docker-up COMPOSE_LLM=cpu
# make local-docker-up COMPOSE_LLM=gpu
# make local-docker-up COMPOSE_LLM=integration
# make local-docker-up COMPOSE_OBS=1
local-docker-up:
	$(LOCAL_COMPOSE) up -d

# --profile '*': a down without it leaves every profiled server running (Docker, Use service profiles). Rendered with
# the local-wiremock scenario, the widest local model: http-mock lives only in that file, and a `down` whose model
# lacks a service treats its container as an orphan and leaves it running.
# make local-docker-down
local-docker-down:
	$(PYTHON) scripts/compose.py run --scenario=local-wiremock --profiles-all down

# make local-docker-logs
# make local-docker-logs COMPOSE_SERVICE=http-mock
local-docker-logs:
	$(LOCAL_COMPOSE) --profiles-all logs -f --tail=200 $(COMPOSE_SERVICE)

# make local-docker-shell
local-docker-shell:
	$(LOCAL_COMPOSE) exec $(COMPOSE_SERVICE) bash

# Renders the merged model of the scenario + COMPOSE_LLM + COMPOSE_OBS without starting anything.
# make local-docker-config COMPOSE_LLM=cpu COMPOSE_OBS=1
local-docker-config:
	$(LOCAL_COMPOSE) config

# One service alone, for running the bot on the host against it: naming a service on the command line makes Compose
# enable its profile itself, so nothing else starts. The GGUFs come from the `models` volume (local-docker-models);
# the local scenario publishes the port on 127.0.0.1:6969, which is what a host-run bot needs.
# make local-docker-llm
# make local-docker-llm COMPOSE_GPU=1
local-docker-llm:
	$(LOCAL_COMPOSE) up -d $(if $(COMPOSE_GPU),llama-server-gpu,llama-server-cpu)

# Load the GGUFs and the chat template into the `models` volume — once per host, through the Docker API (tar over
# stdin), not a bind: the daemon resolves binds against its own filesystem and cannot see a checkout on a network
# share (DEPLOYMENT, One service alone). Verify the hashes it prints against DEPLOYMENT, Profiles.
# make local-docker-models
# make local-docker-models COMPOSE_MODELS_SRC=/mnt/models
local-docker-models:
	@ls "$(COMPOSE_MODELS_SRC)"/*.gguf >/dev/null 2>&1 || { echo "no .gguf in $(COMPOSE_MODELS_SRC)"; exit 2; }
	tar -C "$(COMPOSE_MODELS_SRC)" -cf - -- *.gguf | docker run --rm -i -v $(COMPOSE_PROJECT)_models:/m alpine:3.21 sh -c \
		'tar -xf - -C /m && cd /m && sha256sum *.gguf'
	tar -C docker -cf - -- gemma-chat-template.jinja | docker run --rm -i -v $(COMPOSE_PROJECT)_models:/m alpine:3.21 \
		sh -c 'tar -xf - -C /m'
	@echo "loaded into $(COMPOSE_PROJECT)_models; compare hashes with docs/DEPLOYMENT.md, then restart the servers"

# The double alone on 127.0.0.1:8080 — the local-wiremock scenario is what publishes it; over smlq-net alone a host
# binary cannot reach it. Point llm.endpoint at http://127.0.0.1:8080 for the duration.
# make local-wiremock-up
local-wiremock-up:
	$(PYTHON) scripts/compose.py run --scenario=local-wiremock --llm=integration up -d http-mock

# ── Production Compose ──
# Always the `prod` scenario: the release image, read-only rootfs, restart always. COMPOSE_LLM=integration is refused
# by scripts/compose.py, so a test double never reaches a production graph by a stray variable.
# make prod-up
# make prod-up COMPOSE_LLM=cpu
# make prod-up COMPOSE_LLM=gpu
# make prod-up COMPOSE_OBS=1 COMPOSE_LLM=cpu
prod-up:
	$(PROD_COMPOSE) up -d

# make prod-down
prod-down:
	$(PROD_COMPOSE) --profiles-all down

# make prod-logs
# make prod-logs COMPOSE_SERVICE=llama-server-cpu
prod-logs:
	$(PROD_COMPOSE) --profiles-all logs -f --tail=200 $(COMPOSE_SERVICE)

# make prod-shell
prod-shell:
	$(PROD_COMPOSE) exec $(COMPOSE_SERVICE) bash

# The first login needs a TTY and the bot stopped, so two TDLib instances never share the session directory
# (DEPLOYMENT, First-time login): stop, run the image's entrypoint once interactively, start the service again.
# make prod-login
prod-login:
	$(PROD_COMPOSE) stop $(COMPOSE_SERVICE)
	$(PROD_COMPOSE) run --rm --no-deps -it $(COMPOSE_SERVICE)
	$(PROD_COMPOSE) up -d

# make prod-config COMPOSE_LLM=gpu
prod-config:
	$(PROD_COMPOSE) config

# make prod-llm
# make prod-llm COMPOSE_GPU=1
prod-llm:
	$(PROD_COMPOSE) up -d $(if $(COMPOSE_GPU),llama-server-gpu,llama-server-cpu)

# The models volume is the same one under either scenario, so the local target is the recipe.
# make prod-models
prod-models:
	@$(MAKE) local-docker-models
