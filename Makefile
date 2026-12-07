VERSION := $(shell cat VERSION)
# The default follows the host, like PYTHON below: msvc-debug needs cl and the msvc Conan profile, which do not exist
# on Linux, and clang-22-libcxx-debug needs clang-22, which does not exist on Windows. Every command still takes
# PRESET=<preset>; this is what a bare `make build` resolves to.
PRESET  ?= $(if $(filter Windows_NT,$(OS)),msvc-debug,clang-22-libcxx-debug)

# ── Common toolchain, dependency, build and test inputs ──
# The multi-step recipes (deps, lint, local-lock, coverage, smoke) are Python 3 standard-library scripts under scripts/.
# This is the interpreter that runs them: python3 on Linux, python on Windows, where python3 does not exist.
PYTHON ?= $(if $(filter Windows_NT,$(OS)),python,python3)

# ── Toolchains & Conan ──
# Sanitizer presets keep their suffix: their Conan profiles include the base profile and instrument the first-party
# libraries, so the sanitizers see inside aw::tpl and aw::tobus.
CONAN_PROFILE := $(if $(filter %-asan %-tsan,$(PRESET)),$(PRESET),$(subst .,-,$(basename $(subst -,.,$(PRESET)))))
CONAN_PROFILE_PATH := conan/profiles/$(CONAN_PROFILE)
CONAN_ARGS    = --profile=$(CONAN_PROFILE_PATH) --build-type=$(BUILD_TYPE)
BUILD_TYPE    := $(if $(filter %-release,$(PRESET)),Release,Debug)
CONAN_DEPS_BUILD ?= missing
CONAN_FILE       ?= conan/conanfile.py
CONAN_LOCK       ?= conan/conan.lock
EXT_RECIPES   := $(patsubst %/,%,$(dir $(wildcard conan/recipes/*/conanfile.py)))

# ── Format and lint inputs ──
CLANG_FORMAT ?= clang-format-22
CLANG_TIDY   ?= clang-tidy-22
CLANGXX      ?= clang++-22
LINT_PRESET  ?= clang-22-libcxx-lint
# The one way to run `make local-gate` on a host without the clang-22 tools (Windows). Without it a missing tool fails
# the lint; a skip that reads as success is how an unlinted change reaches CI.
LINT_SKIP    ?=
# EXCLUDE_FROM_ALL targets must be listed here or their sources are never linted; the lint recipe checks it.
LINT_TARGETS ?= all smlq_sfw_tdlib_leak_probe
# Empty means serial. Test cases of one binary never overlap (RESOURCE_LOCK); binaries run side by side.
CTEST_JOBS   ?= --parallel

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

# ── Sanitizers and coverage inputs ──
ASAN_PRESET     ?= gcc-15-asan
TSAN_PRESET     ?= gcc-15-tsan
TSAN_SETARCH    ?= setarch $$(uname -m) -R
COVERAGE_PRESET ?= gcc-15-coverage
COVERAGE_XML    ?= coverage.xml
COVERAGE_HTML   ?= htmlcov
GCOV            ?= gcov-15
GCOVR_FILTERS   ?= app/ lib/
GCOVR_EXCLUDES  ?= lib/.*/tests/ app/tests/ app/main.cpp
GCOVR_OPTS      ?= --gcov-ignore-errors=no_working_dir_found --gcov-ignore-parse-errors=negative_hits.warn_once_per_file \
                   --exclude-unreachable-branches --exclude-throw-branches --print-summary

# ── File discovery ──
CPP_DIRS         := app lib
CPP_EXTS         := cpp cxx c hpp hxx h
CPP_FIND_ARGS    := $(patsubst %,-o -name '*.%',$(CPP_EXTS))
CPP_FILES        = $(shell find $(CPP_DIRS) -type f \( -false $(CPP_FIND_ARGS) \) 2>/dev/null)
CPP_SOURCE_FILES = $(shell find $(CPP_DIRS) -type f \( -name '*.cpp' -o -name '*.cxx' -o -name '*.c' \) 2>/dev/null)
# The other OS's platform sources are in no CMake target on this host, so clang-tidy cannot see them; scripts/lint.py
# syntax-checks the ones that need no OS headers.
OTHER_OS_SRC     := $(if $(filter Windows_NT,$(OS)),posix,win32)
OTHER_OS_TWIN_SOURCES := $(wildcard lib/shared/platform/src/$(OTHER_OS_SRC)/*.cpp)
LINT_SOURCE_FILES = $(shell find $(CPP_DIRS) -type f \( -name '*.cpp' -o -name '*.cxx' -o -name '*.c' \) \
                         -not -path '*/src/$(OTHER_OS_SRC)/*' -not -name '$(OTHER_OS_SRC)_test.cpp' 2>/dev/null)
# The installed executable of the current preset (relative to the repository root; `./` so a shell never consults PATH).
SMLQ_BIN         := $(if $(filter Windows_NT,$(OS)),,./)dist/$(PRESET)/bin/smlq_sfw$(if $(filter Windows_NT,$(OS)),.exe)

.PHONY: help deps ext-deps format lint configure build test asan tsan coverage local-clean install local-update-deps create-deps ctest-only local-quick local-gate smoke local-run local-lock ci-lock-check rules-check \
        ci-docker-check local-docker-up local-docker-down local-docker-logs local-docker-shell local-docker-config local-docker-llm local-docker-models local-wiremock-up \
        prod-up prod-down prod-logs prod-shell prod-login prod-config prod-llm prod-models

# The zones are the ones docs/DEVELOPMENT.md names: common targets run in CI and locally, ci-* only in the pipeline,
# local-* on a developer's box, prod-* against the production Compose scenario. One line per target.
help:
	@echo "smlq_sfw Makefile (v$(VERSION), default PRESET=$(PRESET))"
	@echo ""
	@echo "Common — CI and local:"
	@echo "  make deps / ext-deps         Install the Conan dependencies for PRESET (cached ones; the local recipes)"
	@echo "  make configure / build       Configure; build and install into dist/<preset>"
	@echo "  make test / ctest-only       Run the ctest suite (test builds first; ctest-only runs the binaries as they are)"
	@echo "  make format                  Rewrite every C/C++ file with clang-format"
	@echo "  make lint                    scripts' unit tests, then clang-format check and clang-tidy ($(LINT_PRESET)); LINT_SKIP=1 without the tools"
	@echo "  make rules-check             Fail when docs/DOMAIN_RULES.md is stale or cites a test case that no longer exists"
	@echo "  make smoke                   Start the installed dist/<preset>/bin/smlq_sfw with --version and --help (no credentials)"
	@echo "  make asan / tsan             Build and run the tests under ASan+UBSan ($(ASAN_PRESET)) / TSan ($(TSAN_PRESET))"
	@echo "  make coverage                Build, test, and write the coverage report ($(COVERAGE_PRESET))"
	@echo ""
	@echo "CI — read-only checks that never update anything:"
	@echo "  make ci-lock-check           Fail when conan/conan.lock is out of date with conanfile.py"
	@echo "  make ci-docker-check         Fail when a compose file breaks a rule: unpinned image, depends_on outside its fragment, a scenario that adds a service"
	@echo ""
	@echo "Local developer loop:"
	@echo "  make local-quick DOMAIN=<d>  Build and run one domain's tests: core|platform|qr|telemetry|llm|channel_tg|brain|app"
	@echo "  make local-gate              Commit gate: format, test, lint, rules-check"
	@echo "  make local-run               deps -> build -> install -> start dist/<preset>/bin/smlq_sfw"
	@echo "  make local-lock              Refresh conan/conan.lock with Conan --update (run make deps first); commit the result"
	@echo "  make local-update-deps       Pull ../tpl and ../tobus, drop their Conan packages, and make deps again"
	@echo "  make local-clean             Remove build/, dist/, and coverage artifacts"
	@echo ""
	@echo "Local Compose — the development container (dev build, source mounted, bash):"
	@echo "  make local-docker-up         Up; COMPOSE_LLM=<cpu|gpu|integration> adds that server and makes the container wait for it"
	@echo "  make local-docker-down       Stop every local service of every profile, the WireMock double included"
	@echo "  make local-docker-logs       Follow COMPOSE_SERVICE's logs (default smlq_sfw)"
	@echo "  make local-docker-shell      bash in the development container"
	@echo "  make local-docker-config     Render the merged model (same COMPOSE_* variables), without starting anything"
	@echo "  make local-docker-llm        Start only the model server, for a bot run on the host; COMPOSE_GPU=1 for CUDA"
	@echo "  make local-docker-models     Load the GGUFs from ./data/llm into the models volume (once per host); prints their SHA-256"
	@echo ""
	@echo "Local WireMock — a bot on the host against the double:"
	@echo "  make local-wiremock-up       http-mock alone on 127.0.0.1:8080"
	@echo ""
	@echo "Production Compose — the release image, read-only, restart always (same COMPOSE_* variables; integration is refused):"
	@echo "  make prod-up / prod-down / prod-logs / prod-shell / prod-config / prod-llm / prod-models   As their local-docker-* counterparts"
	@echo "  make prod-login              First login: stop the bot, run its entrypoint once with a TTY, start it again"
	@echo ""
	@echo "Scenarios and their files: docs/DEPLOYMENT.md. Variables: docs/DEVELOPMENT.md."

create-deps:
	$(PYTHON) scripts/deps.py create $(CONAN_ARGS) ../tpl ../tobus

ext-deps:
	@$(if $(EXT_RECIPES),$(PYTHON) scripts/deps.py create $(CONAN_ARGS) $(EXT_RECIPES),echo "No local Conan recipes found")

install:
	@$(PYTHON) scripts/siblings.py
	"$(MAKE)" create-deps

DEPS_STAMP := build/$(PRESET)/.deps.stamp
deps: $(DEPS_STAMP)

$(DEPS_STAMP): $(CONAN_FILE) $(CONAN_LOCK) $(CONAN_PROFILE_PATH)
	@"$(MAKE)" install
	@$(PYTHON) scripts/deps.py install $(CONAN_ARGS) --file=$(CONAN_FILE) --lockfile=$(CONAN_LOCK) \
		--build=$(CONAN_DEPS_BUILD) --output=build/$(PRESET) --preset=$(PRESET)
	@touch $@

local-update-deps:
	rm -f $(DEPS_STAMP)
	rm -f build/*/.deps.stamp
	cd ../tpl && git pull
	cd ../tobus && git pull
	conan remove "aw_tpl/*" -c
	conan remove "aw_tobus/*" -c
	"$(MAKE)" deps

FIRST_PARTY_REQUIRES := aw_tpl/* aw_tobus/* tdlib/*
# The two lock targets seed Conan differently, and that is the point: `create` resolves the graph unlocked with
# --update and writes the lock; `check` resolves it against the committed lock and compares the two by recipe
# name/version. Why the first-party recipes are stripped (and stay out of the lock on purpose):
# docs/ARCHITECTURE.md, Build and Test — What is pinned, and what floats.
LOCK_ARGS = --file=$(CONAN_FILE) --profile=$(CONAN_PROFILE_PATH) --build-type=$(BUILD_TYPE) \
            --out=build/$(PRESET)/conan.lock.fresh --committed=$(CONAN_LOCK) --preset=$(PRESET) \
            $(foreach req,$(FIRST_PARTY_REQUIRES),--strip="$(req)")

local-lock: $(DEPS_STAMP)
	$(PYTHON) scripts/lock.py create $(LOCK_ARGS)

# No prerequisite on purpose: $(DEPS_STAMP) lists conanfile.py as a prerequisite, so hanging off it would rebuild the
# stamp first and let `conan install`, not this check, report (or pass) the drift. It only needs the graph to resolve.
ci-lock-check:
	@$(PYTHON) scripts/lock.py check $(LOCK_ARGS)

rules-check:
	@$(PYTHON) scripts/gen_domain_rules.py --check

format:
	@if [ -n "$(CPP_FILES)" ]; then $(CLANG_FORMAT) -i $(CPP_FILES); fi

# One invocation on purpose: LINT_SKIP=1 with a missing tool must end the whole target, not one step of it.
# MAKE_COMMAND, not MAKE: GNU make executes a recipe line that contains $(MAKE) even under `make -n`.
# The scripts' own tests run first, unconditionally: the gate covers nothing else under scripts/, so a broken helper
# (deps, lock, coverage, smoke) can otherwise sit under a green gate.
lint:
	@$(PYTHON) -m unittest discover -s scripts/tests
	@$(PYTHON) scripts/lint.py --make="$(MAKE_COMMAND)" --preset=$(LINT_PRESET) --targets $(LINT_TARGETS) \
		--clang-format=$(CLANG_FORMAT) --clang-tidy=$(CLANG_TIDY) --clangxx=$(CLANGXX) \
		$(if $(filter 1,$(LINT_SKIP)),--skip-if-missing) \
		--format-files $(CPP_FILES) --sources $(LINT_SOURCE_FILES) --twins $(OTHER_OS_TWIN_SOURCES)

CONFIGURE_STAMP := build/$(PRESET)/.configure.stamp
# Every CMakeLists.txt at any depth: a source added to a domain's list must reconfigure the preset, or clang-tidy
# reads a stale compile_commands.json for it.
CMAKE_SOURCES   := CMakeLists.txt $(shell find lib app -name CMakeLists.txt 2>/dev/null)
$(CONFIGURE_STAMP): $(DEPS_STAMP) CMakePresets.json $(CMAKE_SOURCES)
	cmake --preset $(PRESET)
	@touch $@

configure: $(CONFIGURE_STAMP)
build: $(CONFIGURE_STAMP)
	cmake --build --preset $(PRESET) --config $(BUILD_TYPE) --parallel
	cmake --install build/$(PRESET) --config $(BUILD_TYPE) --prefix dist/$(PRESET)

test: build
	@"$(MAKE)" ctest-only

ctest-only:
	ctest --preset $(PRESET) -C $(BUILD_TYPE) --output-on-failure --no-tests=error $(CTEST_JOBS) $(CTEST_ARGS)

QUICK_TARGET = $(if $(filter app,$(DOMAIN)),smlq_sfw_app_tests,$(DOMAIN)_tests)
local-quick: $(CONFIGURE_STAMP)
	@test -n "$(DOMAIN)" || { echo "usage: make local-quick DOMAIN=<domain> [CTEST_ARGS='-R <regex>']"; exit 2; }
	cmake --build --preset $(PRESET) --config $(BUILD_TYPE) --parallel --target $(QUICK_TARGET)
	ctest --preset $(PRESET) -C $(BUILD_TYPE) --output-on-failure --no-tests=error $(CTEST_JOBS) -L '^$(DOMAIN)$$' $(CTEST_ARGS)

# Commit gate: everything AGENTS.md requires, fail-fast. Never narrowed by hand.
local-gate:
	"$(MAKE)" format
	"$(MAKE)" test
	"$(MAKE)" lint
	"$(MAKE)" rules-check
	@echo "GATE PASSED ($(PRESET))"

asan:
	"$(MAKE)" test PRESET=$(ASAN_PRESET)

tsan:
	"$(MAKE)" build PRESET=$(TSAN_PRESET)
	@if command -v setarch >/dev/null 2>&1; then \
		$(TSAN_SETARCH) "$(MAKE)" ctest-only PRESET=$(TSAN_PRESET); \
	else \
		"$(MAKE)" ctest-only PRESET=$(TSAN_PRESET); \
	fi

coverage:
	$(PYTHON) scripts/coverage.py --make="$(MAKE_COMMAND)" --preset=$(COVERAGE_PRESET) --gcov=$(GCOV) \
		--filters $(GCOVR_FILTERS) --excludes $(GCOVR_EXCLUDES) --xml=$(COVERAGE_XML) --html=$(COVERAGE_HTML) \
		$(if $(GCOVR_OPTS),-- $(GCOVR_OPTS))

local-clean:
	cmake -E rm -rf build dist $(COVERAGE_HTML) $(COVERAGE_XML)

local-run: build
	$(SMLQ_BIN)

smoke: build
	@$(PYTHON) scripts/smoke.py $(SMLQ_BIN) $(VERSION)

# ── CI-only checks ──
ci-docker-check:
	@$(PYTHON) scripts/compose.py check

# ── Local Compose ──
# The `local` scenario is the development container (docker/compose.local.yml): dev build, the source tree mounted,
# bash. The bot is started from that shell, not by these targets; `prod-up` is the one that runs it in Compose.
local-docker-up:
	$(LOCAL_COMPOSE) up -d

# --profile '*': a down without it leaves every profiled server running (Docker, Use service profiles). Rendered with
# the local-wiremock scenario, the widest local model: http-mock lives only in that file, and a `down` whose model
# lacks a service treats its container as an orphan and leaves it running.
local-docker-down:
	$(PYTHON) scripts/compose.py run --scenario=local-wiremock --profiles-all down

local-docker-logs:
	$(LOCAL_COMPOSE) --profiles-all logs -f --tail=200 $(COMPOSE_SERVICE)

local-docker-shell:
	$(LOCAL_COMPOSE) exec $(COMPOSE_SERVICE) bash

# Renders the merged model of the scenario + COMPOSE_LLM + COMPOSE_OBS without starting anything.
local-docker-config:
	$(LOCAL_COMPOSE) config

# One service alone, for running the bot on the host against it: naming a service on the command line makes Compose
# enable its profile itself, so nothing else starts. The GGUFs come from the `models` volume (local-docker-models);
# the local scenario publishes the port on 127.0.0.1:6969, which is what a host-run bot needs.
local-docker-llm:
	$(LOCAL_COMPOSE) up -d $(if $(COMPOSE_GPU),llama-server-gpu,llama-server-cpu)

# Load the GGUFs and the chat template into the `models` volume — once per host, through the Docker API (tar over
# stdin), not a bind: the daemon resolves binds against its own filesystem and cannot see a checkout on a network
# share (DEPLOYMENT, One service alone). Verify the hashes it prints against DEPLOYMENT, Profiles.
local-docker-models:
	@ls "$(COMPOSE_MODELS_SRC)"/*.gguf >/dev/null 2>&1 || { echo "no .gguf in $(COMPOSE_MODELS_SRC)"; exit 2; }
	tar -C "$(COMPOSE_MODELS_SRC)" -cf - -- *.gguf | docker run --rm -i -v $(COMPOSE_PROJECT)_models:/m alpine:3.21 sh -c \
		'tar -xf - -C /m && cd /m && sha256sum *.gguf'
	tar -C docker -cf - -- gemma-chat-template.jinja | docker run --rm -i -v $(COMPOSE_PROJECT)_models:/m alpine:3.21 \
		sh -c 'tar -xf - -C /m'
	@echo "loaded into $(COMPOSE_PROJECT)_models; compare hashes with docs/DEPLOYMENT.md, then restart the servers"

# The double alone on 127.0.0.1:8080 — the local-wiremock scenario is what publishes it; over smlq-net alone a host
# binary cannot reach it. Point llm.endpoint at http://127.0.0.1:8080 for the duration.
local-wiremock-up:
	$(PYTHON) scripts/compose.py run --scenario=local-wiremock --llm=integration up -d http-mock

# ── Production Compose ──
# Always the `prod` scenario: the release image, read-only rootfs, restart always. COMPOSE_LLM=integration is refused
# by scripts/compose.py, so a test double never reaches a production graph by a stray variable.
prod-up:
	$(PROD_COMPOSE) up -d

prod-down:
	$(PROD_COMPOSE) --profiles-all down

prod-logs:
	$(PROD_COMPOSE) --profiles-all logs -f --tail=200 $(COMPOSE_SERVICE)

prod-shell:
	$(PROD_COMPOSE) exec $(COMPOSE_SERVICE) bash

# The first login needs a TTY and the bot stopped, so two TDLib instances never share the session directory
# (DEPLOYMENT, First-time login): stop, run the image's entrypoint once interactively, start the service again.
prod-login:
	$(PROD_COMPOSE) stop $(COMPOSE_SERVICE)
	$(PROD_COMPOSE) run --rm --no-deps -it $(COMPOSE_SERVICE)
	$(PROD_COMPOSE) up -d

prod-config:
	$(PROD_COMPOSE) config

prod-llm:
	$(PROD_COMPOSE) up -d $(if $(COMPOSE_GPU),llama-server-gpu,llama-server-cpu)

# The models volume is the same one under either scenario, so the local target is the recipe.
prod-models:
	@$(MAKE) local-docker-models
