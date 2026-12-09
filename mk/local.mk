# The developer's loop and the local Compose targets: the inner test cycle, the commit gate, the lock and dependency
# refreshes, cleaning, running and smoke-testing the installed binary; then the development container (`local`
# scenario) and the WireMock double for a bot run on the host. Reads PYTHON, the COMPOSE_* inputs, DEPS_STAMP,
# CONFIGURE_STAMP, SMLQ_BIN and VERSION from the root Makefile; LOCK_ARGS comes from ci.mk. The production Compose
# targets are mk/prod.mk's.

LOCAL_COMPOSE = $(PYTHON) scripts/compose.py run --scenario=local --llm=$(COMPOSE_LLM) $(if $(COMPOSE_OBS),--obs)

.PHONY: local-update-deps local-lock local-quick local-gate local-clean local-run smoke \
        local-docker-up local-docker-all local-docker-down local-docker-logs local-docker-shell local-docker-config \
        local-docker-llm local-docker-models local-docker-obs local-stack local-wiremock-up

# make local-update-deps PRESET=clang-22-libcxx-debug
local-update-deps:
	rm -f $(DEPS_STAMP)
	rm -f build/*/.deps.stamp
	cd ../tpl && git pull
	cd ../tobus && git pull
	conan remove "aw_tpl/*" -c
	conan remove "aw_tobus/*" -c
	"$(MAKE)" deps

# The explicit lock refresh; how it and ci-lock-check seed Conan differently is written next to LOCK_ARGS in ci.mk.
# make local-lock PRESET=gcc-15-debug
local-lock: $(DEPS_STAMP)
	$(PYTHON) scripts/lock.py create $(LOCK_ARGS)

# Every domain `local-quick` accepts: `<domain>_tests` is the target, app's is smlq_sfw_app_tests. An unknown DOMAIN
# is a typo in the command line, not a ctest filter, so it fails while the makefiles are read — before configure,
# build or ctest. The empty one the recipe's first line catches.
QUICK_DOMAINS := core platform qr telemetry llm storage channel_tg brain app
QUICK_TARGET  = $(if $(filter app,$(DOMAIN)),smlq_sfw_app_tests,$(DOMAIN)_tests)
ifneq ($(DOMAIN),)
  ifeq ($(filter $(DOMAIN),$(QUICK_DOMAINS)),)
    $(error DOMAIN=$(DOMAIN) is not one of: $(QUICK_DOMAINS))
  endif
endif
# make local-quick DOMAIN=brain PRESET=clang-22-libcxx-debug
# make local-quick DOMAIN=core CTEST_ARGS='-R trace'
local-quick: $(CONFIGURE_STAMP)
	@test -n "$(DOMAIN)" || { echo "usage: make local-quick DOMAIN=<domain> [CTEST_ARGS='-R <regex>']" >&2; exit 2; }
	cmake --build --preset $(PRESET) --config $(BUILD_TYPE) --parallel --target $(QUICK_TARGET)
	ctest --preset $(PRESET) -C $(BUILD_TYPE) --output-on-failure --no-tests=error $(CTEST_JOBS) -L '^$(DOMAIN)$$' $(CTEST_ARGS)

# Commit gate: everything AGENTS.md requires, fail-fast. Never narrowed by hand.
# make local-gate PRESET=clang-22-libcxx-debug
# make local-gate PRESET=msvc-debug LINT_SKIP=1
local-gate:
	"$(MAKE)" format
	"$(MAKE)" lines-check
	"$(MAKE)" test
	"$(MAKE)" lint
	"$(MAKE)" rules-check
	"$(MAKE)" debt-check
	"$(MAKE)" docs-check
	@echo "GATE PASSED ($(PRESET))"

# An empty COVERAGE_HTML or COVERAGE_XML would make the removal below delete whatever an empty word names, so both
# are checked first; `--` keeps a path that starts with `-` from reading as an option.
# make local-clean
local-clean:
	@[ -n "$(COVERAGE_HTML)" ] && [ -n "$(COVERAGE_XML)" ] \
		|| { echo "ERROR: COVERAGE_HTML/COVERAGE_XML is empty -- refusing to delete" >&2; exit 2; }
	cmake -E rm -rf build dist
	cmake -E rm -rf -- "$(COVERAGE_HTML)" "$(COVERAGE_XML)"

# make local-run PRESET=gcc-15-debug
local-run: build
	$(SMLQ_BIN)

# make smoke PRESET=clang-22-libcxx-debug
smoke: build
	@$(PYTHON) scripts/smoke.py $(SMLQ_BIN) $(VERSION)

# ── Local Compose ──
# The `local` scenario is the development container (docker/compose.local.yml): dev build, the source tree mounted,
# bash. The bot is started from that shell, not by these targets; `prod-up` is the one that runs it in Compose.
# The scenarios and their files: DOCKER, Compose services.
# make local-docker-up
# make local-docker-up COMPOSE_LLM=cpu
# make local-docker-up COMPOSE_LLM=gpu
# make local-docker-up COMPOSE_LLM=integration
# make local-docker-up COMPOSE_OBS=1
local-docker-up:
	$(LOCAL_COMPOSE) up -d

# The container counterpart of local-stack: the development container, the model server (COMPOSE_LLM=<cpu|gpu>, whose
# profile the container waits for) and, with COMPOSE_OBS=1, the dashboards, then `make local-run` inside the container.
# That builds from the mounted tree and ./build — the image is built once and never again for a code change — and
# blocks until Ctrl+C; `local-docker-down` stops the containers afterwards. The GGUFs still go in once per host with
# local-docker-models, and config.json must name the Compose service endpoints (LOCAL, The development container); a
# second file for the container goes in as SMLQ_CONFIG_PATH=<path inside the mounted tree>.
# make local-docker-all COMPOSE_LLM=gpu
# make local-docker-all COMPOSE_LLM=gpu COMPOSE_OBS=1 SMLQ_CONFIG_PATH=config.docker.json
local-docker-all:
	"$(MAKE)" local-docker-up
	$(LOCAL_COMPOSE) exec $(if $(SMLQ_CONFIG_PATH),-e SMLQ_CONFIG_PATH=$(SMLQ_CONFIG_PATH)) "$(COMPOSE_SERVICE)" make local-run

# --profile '*': a down without it leaves every profiled server running (Docker, Use service profiles). Rendered with
# the local-wiremock scenario, the widest local model: http-mock lives only in that file, and a `down` whose model
# lacks a service treats its container as an orphan and leaves it running.
# make local-docker-down
local-docker-down:
	$(PYTHON) scripts/compose.py run --scenario=local-wiremock --profiles-all down

# make local-docker-logs
# make local-docker-logs COMPOSE_SERVICE=http-mock
local-docker-logs:
	$(LOCAL_COMPOSE) --profiles-all logs -f --tail=200 "$(COMPOSE_SERVICE)"

# make local-docker-shell
local-docker-shell:
	$(LOCAL_COMPOSE) exec "$(COMPOSE_SERVICE)" bash

# Renders the merged model of the scenario + COMPOSE_LLM + COMPOSE_OBS without starting anything.
# make local-docker-config COMPOSE_LLM=cpu COMPOSE_OBS=1
local-docker-config:
	$(LOCAL_COMPOSE) config

# The reply server and its embedding server alone, for running the bot on the host against them: naming a service on
# the command line makes Compose enable its profile itself, so nothing else starts. The GGUFs come from the `models`
# volume (local-docker-models); the local scenario publishes the reply server on 127.0.0.1:6969 and the embedding
# server on 127.0.0.1:6970, which is what a host-run bot sets as llm.endpoint and llm.embedding_endpoint.
# make local-docker-llm
# make local-docker-llm COMPOSE_GPU=1
local-docker-llm:
	$(LOCAL_COMPOSE) up -d $(if $(COMPOSE_GPU),llama-server-gpu llama-embed-gpu,llama-server-cpu llama-embed-cpu)

# Load the GGUFs and the chat template into the `models` volume — once per host, through the Docker API (tar over
# stdin), not a bind: the daemon resolves binds against its own filesystem and cannot see a checkout on a network
# share (LOCAL, One service alone). Verify the hashes it prints against DOCKER, Profiles.
# make local-docker-models
# make local-docker-models COMPOSE_MODELS_SRC=/mnt/models
local-docker-models:
	@ls "$(COMPOSE_MODELS_SRC)"/*.gguf >/dev/null 2>&1 || { echo "no .gguf in $(COMPOSE_MODELS_SRC)"; exit 2; }
	tar -C "$(COMPOSE_MODELS_SRC)" -cf - -- *.gguf | docker run --rm -i -v $(COMPOSE_PROJECT)_models:/m alpine:3.21 sh -c \
		'tar -xf - -C /m && cd /m && sha256sum *.gguf'
	tar -C docker -cf - -- gemma-chat-template.jinja | docker run --rm -i -v $(COMPOSE_PROJECT)_models:/m alpine:3.21 \
		sh -c 'tar -xf - -C /m'
	@echo "loaded into $(COMPOSE_PROJECT)_models; compare hashes with docs/DOCKER.md, then restart the servers"

# Prometheus + Grafana alone, for a bot run on the host (`make local-run` on any preset): the scrape config's
# smlq_sfw_host job reaches it as host.docker.internal:9090 — on the default loopback bind under Docker Desktop,
# with "metrics_bind": "0.0.0.0:9090" on a Linux Docker Engine (DOCKER, Observability profile). Grafana opens on
# 127.0.0.1:3000.
# make local-docker-obs
local-docker-obs:
	$(LOCAL_COMPOSE) up -d prometheus grafana

# A bot run on the host with its Docker sidecars, in one go: the model server (the double with
# COMPOSE_LLM=integration), the dashboards with COMPOSE_OBS=1, then local-run — which builds first and blocks
# until Ctrl+C. The model loads for a while after `up`; until /health on 127.0.0.1:6969 answers, the bot's first
# replies are the fallback text. COMPOSE_GPU=1 picks the CUDA server. The GGUFs still go in once per host with
# local-docker-models.
# make local-stack
# make local-stack COMPOSE_GPU=1 COMPOSE_OBS=1
# make local-stack COMPOSE_LLM=integration
local-stack:
	"$(MAKE)" $(if $(filter integration,$(COMPOSE_LLM)),local-wiremock-up,local-docker-llm)
	$(if $(COMPOSE_OBS),"$(MAKE)" local-docker-obs)
	"$(MAKE)" local-run

# The double alone on 127.0.0.1:8080 — the local-wiremock scenario is what publishes it; over smlq-net alone a host
# binary cannot reach it. Point llm.endpoint at http://127.0.0.1:8080 for the duration.
# make local-wiremock-up
local-wiremock-up:
	$(PYTHON) scripts/compose.py run --scenario=local-wiremock --llm=integration up -d http-mock
