VERSION := $(shell cat VERSION)
# The default follows the host, like PYTHON below: msvc-debug needs cl and the msvc Conan profile, which do not exist
# on Linux, and clang-22-libcxx-debug needs clang-22, which does not exist on Windows. Every command still takes
# PRESET=<preset>; this is what a bare `make build` resolves to.
PRESET  ?= $(if $(filter Windows_NT,$(OS)),msvc-debug,clang-22-libcxx-debug)

# ── Helpers ──
# The multi-step recipes (deps, lint, lock, coverage, smoke) are Python 3 standard-library scripts under scripts/.
# This is the interpreter that runs them: python3 on Linux, python on Windows, where python3 does not exist.
PYTHON ?= $(if $(filter Windows_NT,$(OS)),python,python3)

# ── Toolchains & Conan ──
# The sanitizer presets keep their suffix: conan/profiles/gcc-15-tsan (and -asan) include the base profile and build
# the first-party libraries instrumented, so the sanitizers see inside aw::tpl and aw::tobus.
CONAN_PROFILE := $(if $(filter %-asan %-tsan,$(PRESET)),$(PRESET),$(subst .,-,$(basename $(subst -,.,$(PRESET)))))
CONAN_PROFILE_PATH := conan/profiles/$(CONAN_PROFILE)
CONAN_ARGS    = --profile=$(CONAN_PROFILE_PATH) --build-type=$(BUILD_TYPE)
BUILD_TYPE    := $(if $(filter %-release,$(PRESET)),Release,Debug)
CONAN_DEPS_BUILD ?= missing # or never
CONAN_FILE       ?= conan/conanfile.py
CONAN_LOCK       ?= conan/conan.lock
EXT_RECIPES   := $(patsubst %/,%,$(dir $(wildcard conan/recipes/*/conanfile.py)))

# ── Format & Lint ──
CLANG_FORMAT ?= clang-format-22
CLANG_TIDY   ?= clang-tidy-22
CLANGXX      ?= clang++-22
LINT_PRESET  ?= clang-22-libcxx-lint
# The one way to run `make gate` on a host without the clang-22 tools (Windows): LINT_SKIP=1. Without it a missing
# tool fails the lint; a skip that reads as success is how an unlinted change reaches CI.
LINT_SKIP    ?=
# EXCLUDE_FROM_ALL targets must be listed here or their sources are never linted; the lint recipe checks it.
LINT_TARGETS ?= all smlq_sfw_tdlib_leak_probe
# Empty means serial. Test cases of one binary never overlap (RESOURCE_LOCK); binaries run side by side.
CTEST_JOBS   ?= --parallel

# ── Compose ──
# The files live under docker/; scripts/compose.py adds --project-directory and the right -f files (DEPLOYMENT).
# DOCKER_LLM=<cpu|gpu|integration> applies that profile's overlay — the bot's depends_on lives there, not in
# compose.yml, because a depends_on in the base file would start a model server even under no profile. Empty: the
# bot alone. DOCKER_FLAVOUR=<dev|prod> the environment override, empty for the bare graph.
# DOCKER_OBS=1 adds the observability profile (Prometheus + Grafana over the bot's /metrics) beside either of those.
DOCKER_LLM     ?=
DOCKER_FLAVOUR ?=
DOCKER_OBS     ?=
DOCKER_SERVICE ?= smlq_sfw
DOCKER_GPU     ?= # 1: the CUDA llama.cpp server instead of the CPU one (docker-llm)
DOCKER = $(PYTHON) scripts/compose.py run --llm=$(DOCKER_LLM) --flavour=$(DOCKER_FLAVOUR) $(if $(DOCKER_OBS),--obs)
# The `name:` of docker/compose.yml; its volumes are <project>_<name>, which docker-models mounts by hand.
COMPOSE_PROJECT ?= smlq

# ── Sanitizers & Coverage ──
ASAN_PRESET     ?= gcc-15-asan
TSAN_PRESET     ?= gcc-15-tsan
TSAN_SETARCH    ?= setarch $$(uname -m) -R
COVERAGE_PRESET ?= gcc-15-coverage
COVERAGE_XML    ?= coverage.xml
COVERAGE_HTML   ?= htmlcov
GCOV            ?= gcov-15
GCOVR_FILTERS   ?= app/ lib/
GCOVR_EXCLUDES  ?= lib/.*/tests/ app/tests/ app/main.cpp
# gcov-15 reports a negative hit count on the unreachable return after an exhaustive switch (GCC PR 68080): the
# case counts it sums exceed the function's entry count, and the remainder lands on the line after the switch.
# gcovr treats that as a parse error and produces no report at all, so the one known bug is a warning, not fatal.
GCOVR_OPTS      ?= --gcov-ignore-errors=no_working_dir_found --gcov-ignore-parse-errors=negative_hits.warn_once_per_file \
                   --exclude-unreachable-branches --exclude-throw-branches --print-summary

# ── File discovery (deferred evaluation) ──
CPP_DIRS         := app lib
CPP_EXTS         := cpp cxx c hpp hxx h
CPP_FIND_ARGS    := $(patsubst %,-o -name '*.%',$(CPP_EXTS))
CPP_FILES        = $(shell find $(CPP_DIRS) -type f \( -false $(CPP_FIND_ARGS) \) 2>/dev/null)
CPP_SOURCE_FILES = $(shell find $(CPP_DIRS) -type f \( -name '*.cpp' -o -name '*.cxx' -o -name '*.c' \) 2>/dev/null)
# The other OS's halves of lib/shared/platform are in no CMake target on this host, so clang-tidy cannot see
# them; scripts/lint.py syntax-checks the ones that need no OS headers (which ones it skips is decided there).
OTHER_OS_SRC     := $(if $(filter Windows_NT,$(OS)),posix,win32)
OTHER_OS_TWIN_SOURCES := $(wildcard lib/shared/platform/src/$(OTHER_OS_SRC)/*.cpp)
LINT_SOURCE_FILES = $(shell find $(CPP_DIRS) -type f \( -name '*.cpp' -o -name '*.cxx' -o -name '*.c' \) \
                        -not -path '*/src/$(OTHER_OS_SRC)/*' -not -name '$(OTHER_OS_SRC)_test.cpp' 2>/dev/null)
# The installed executable of the current preset (relative to the repository root; `./` so a shell never
# consults PATH).
SMLQ_BIN         := $(if $(filter Windows_NT,$(OS)),,./)dist/$(PRESET)/bin/smlq_sfw$(if $(filter Windows_NT,$(OS)),.exe)

.PHONY: help deps ext-deps format lint configure build test asan tsan coverage clean install update-deps create-deps ctest-only quick gate smoke run lock lock-check rules-check \
        docker-up docker-down docker-logs docker-shell docker-login docker-config docker-check docker-llm docker-wiremock docker-models

help:
	@echo "smlq_sfw Makefile (v$(VERSION), default PRESET=$(PRESET))"
	@echo ""
	@echo "Targets:"
	@echo "  make help      Show this help message"
	@echo "  make deps      Install cached Conan dependencies for PRESET"
	@echo "  make ext-deps  Build local external Conan recipes for PRESET"
	@echo "  make format    Format all C/C++ files with clang-format"
	@echo "  make quick     Build and run one domain's tests: DOMAIN=<core|platform|qr|telemetry|llm|channel_tg|brain|app>"
	@echo "  make gate      Commit gate: format, test, lint ($(PRESET) + $(LINT_PRESET))"
	@echo "  make lint      scripts' unit tests, then clang-format check and clang-tidy through the lint tree ($(LINT_PRESET)); LINT_SKIP=1 when the tools are missing"
	@echo "  make build     Configure, build, and install into dist/<preset>"
	@echo "  make test      Run ctest suite (uses PRESET)"
	@echo "  make smoke     Start the installed dist/<preset>/bin/smlq_sfw with --version and --help (no credentials)"
	@echo "  make asan      Build and run tests with ASan + UBSan ($(ASAN_PRESET))"
	@echo "  make tsan      Build and run tests with TSan ($(TSAN_PRESET))"
	@echo "  make coverage  Build, test, and generate coverage report ($(COVERAGE_PRESET))"
	@echo "  make lock      Refresh conan/conan.lock from conanfile.py for PRESET with Conan --update (run make deps first); commit the result"
	@echo "  make lock-check  Fail when conan/conan.lock is out of date with conanfile.py, resolved against the committed lock (CI's lint job runs it)"
	@echo "  make rules-check  Fail when docs/DOMAIN_RULES.md is stale or cites a test case that no longer exists"
	@echo "  make docker-up         docker compose up -d; DOCKER_LLM=<cpu|gpu|integration> adds the model server, DOCKER_FLAVOUR=<dev|prod> the override, DOCKER_OBS=1 Prometheus + Grafana"
	@echo "  make docker-down       Stop every service of every profile"
	@echo "  make docker-logs       Follow DOCKER_SERVICE's logs (default smlq_sfw), every profile"
	@echo "  make docker-shell      bash in the running bot container"
	@echo "  make docker-login      Interactive first login: stop the bot, run it once with a TTY, start it again"
	@echo "  make docker-config     Render the merged model (DOCKER_LLM, DOCKER_FLAVOUR as for docker-up)"
	@echo "  make docker-check      Fail when a compose file breaks a rule: unpinned image, depends_on outside its overlay, a service an overlay adds"
	@echo "  make docker-llm        Start only the model server — DOCKER_GPU=1 for CUDA; DOCKER_FLAVOUR=dev mounts ./data/llm"
	@echo "  make docker-wiremock   Start only the WireMock double on 127.0.0.1:8080 (DOCKER_FLAVOUR=dev by default), to run the bot on the host against it"
	@echo "  make docker-models    Load the GGUFs from ./data/llm into the models volume (once per host); prints their SHA-256"
	@echo "  make clean     Remove build/, dist/, and coverage artifacts"

create-deps:
	$(PYTHON) scripts/deps.py create $(CONAN_ARGS) ../tpl ../tobus

ext-deps:
	@$(if $(EXT_RECIPES),$(PYTHON) scripts/deps.py create $(CONAN_ARGS) $(EXT_RECIPES),echo "No local Conan recipes found")

# The sibling libraries float on their default branch by owner decision (docs/ARCHITECTURE.md § Build and Test);
# scripts/siblings.py clones a missing one and names the commit each is at.
install:
	@$(PYTHON) scripts/siblings.py
	"$(MAKE)" create-deps

DEPS_STAMP := build/$(PRESET)/.deps.stamp

deps: $(DEPS_STAMP)

# Stamp keeps build/test from re-running conan create/install; re-run `make deps` (or touch inputs) to refresh.
$(DEPS_STAMP): $(CONAN_FILE) $(CONAN_LOCK) $(CONAN_PROFILE_PATH)
	@"$(MAKE)" install
	@$(PYTHON) scripts/deps.py install $(CONAN_ARGS) --file=$(CONAN_FILE) --lockfile=$(CONAN_LOCK) \
		--build=$(CONAN_DEPS_BUILD) --output=build/$(PRESET) --preset=$(PRESET)
	@touch $@

update-deps:
	rm -f $(DEPS_STAMP)
	rm -f build/*/.deps.stamp
	cd ../tpl && git pull
	cd ../tobus && git pull
	conan remove "aw_tpl/*" -c
	conan remove "aw_tobus/*" -c
	"$(MAKE)" deps

# ── Lockfile ──
# conan.lock pins every ConanCenter recipe of the closure, the transitive ones included (openssl and zlib arrive
# through libcurl, tdlib and prometheus-cpp alike). The first-party recipes stay out on purpose: aw_tpl/aw_tobus are packaged from a
# sibling checkout whose VERSION many commits share, and tdlib is pinned by the commit and sha256 in its own
# recipe. A locked first-party recipe would not be reproducible, only harder to update: a new sibling commit
# under the same VERSION makes `conan install` fail on a package id the lock no longer matches, and a VERSION
# bump would be overridden by the stale lock. Hence --lockfile-partial in `deps`.
# The two targets resolve the graph from different seeds, and that is the point. lock-check feeds Conan the
# committed lock (--lockfile-partial --lockfile-clean, never --update), so a ConanCenter range resolves to the
# version it was locked at — in CI as on the box that wrote the lock — and the check is the two files compared
# by recipe name/version, the identity they must share (package ids and timestamps are per configuration and
# are not compared). `make lock` is the one explicit refresh: an empty --lockfile= so a recipe dropped from
# conanfile.py cannot survive from the lock next to it, plus --update.
# ponytail: a direct requirement added or removed while another package still provides it (civetweb through
# prometheus-cpp, fmt through spdlog) leaves the closure — and so the lock — unchanged and is not reported;
# when that matters, have `make lock` write the root's direct refs from `conan graph info` and compare them here.
# Both targets SKIP on Windows: the tdlib recipe adds openssl, zlib and gperf there, so the closure differs by OS
# and the committed lock is the Linux one.
FIRST_PARTY_REQUIRES := aw_tpl/* aw_tobus/* tdlib/*
LOCK_ARGS = --file=$(CONAN_FILE) --profile=$(CONAN_PROFILE_PATH) --build-type=$(BUILD_TYPE) \
            --out=build/$(PRESET)/conan.lock.fresh --committed=$(CONAN_LOCK) --preset=$(PRESET) \
            $(foreach req,$(FIRST_PARTY_REQUIRES),--strip="$(req)")

lock: $(DEPS_STAMP)
	$(PYTHON) scripts/lock.py create $(LOCK_ARGS)

# No prerequisite on purpose: $(DEPS_STAMP) lists conanfile.py as a prerequisite, so hanging off it would rebuild
# the stamp first and let `conan install`, not this check, report (or pass) the drift. lock-check reads a
# conanfile.py that has drifted from the lock; it only needs the graph to resolve. It never refreshes the lock
# from ConanCenter: the graph it builds is the committed one.
lock-check:
	@$(PYTHON) scripts/lock.py check $(LOCK_ARGS)

# docs/DOMAIN_RULES.md is generated from the rows in scripts/gen_domain_rules.py, which also resolves every "pinned
# by" case and section against the test sources. --check writes nothing: a renamed case or an edited row without a
# regenerated catalog fails here, so the catalog's "binding" claim is something the gate verifies rather than trusts.
rules-check:
	@$(PYTHON) scripts/gen_domain_rules.py --check

format:
	@if [ -n "$(CPP_FILES)" ]; then $(CLANG_FORMAT) -i $(CPP_FILES); fi

# One invocation on purpose: LINT_SKIP=1 with a missing tool must end the whole target, not one step of it.
# MAKE_COMMAND, not MAKE: GNU make executes a recipe line that contains $(MAKE) even under `make -n`.
# The scripts' own tests run first, unconditionally: the gate covers nothing else under scripts/, so a broken
# helper (deps, lock, coverage, smoke) can otherwise sit under a green gate. They are pure Python — no compiler —
# so they run on Windows too, where the lint tools are skipped.
lint:
	@$(PYTHON) -m unittest discover -s scripts/tests
	@$(PYTHON) scripts/lint.py --make="$(MAKE_COMMAND)" --preset=$(LINT_PRESET) --targets $(LINT_TARGETS) \
		--clang-format=$(CLANG_FORMAT) --clang-tidy=$(CLANG_TIDY) --clangxx=$(CLANGXX) \
		$(if $(filter 1,$(LINT_SKIP)),--skip-if-missing) \
		--format-files $(CPP_FILES) --sources $(LINT_SOURCE_FILES) --twins $(OTHER_OS_TWIN_SOURCES)

# Stamp keeps build/test/lint from re-running cmake. Ninja re-runs CMake by itself when a CMakeLists.txt changes,
# but `lint` reads compile_commands.json before it builds, so the stamp also depends on the CMake sources: a new
# translation unit is then visible to the "in a CMake target" check the first time.
CONFIGURE_STAMP := build/$(PRESET)/.configure.stamp
# Every CMakeLists.txt at any depth: lib/<layer>/<module>/CMakeLists.txt is three levels down since the layer
# move, and a two-level wildcard silently missed all of them — a source added to a domain's list then never
# reconfigured a preset, and clang-tidy read a stale compile_commands.json.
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

# Inner loop: one domain's test binary. Never a substitute for `make gate`.
quick: $(CONFIGURE_STAMP)
	@test -n "$(DOMAIN)" || { echo "usage: make quick DOMAIN=<core|platform|qr|telemetry|llm|channel_tg|brain|app> [CTEST_ARGS='-R <regex>']"; exit 2; }
	cmake --build --preset $(PRESET) --config $(BUILD_TYPE) --parallel --target $(QUICK_TARGET)
	ctest --preset $(PRESET) -C $(BUILD_TYPE) --output-on-failure --no-tests=error $(CTEST_JOBS) -L '^$(DOMAIN)$$' $(CTEST_ARGS)

# Commit gate: everything AGENTS.md requires, fail-fast.
gate:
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

clean:
	cmake -E rm -rf build dist $(COVERAGE_HTML) $(COVERAGE_XML)

run: build
	$(SMLQ_BIN)

# Startup smoke check for CI: the installed binary must answer --version with ./VERSION and document --config,
# with no config.json, no credentials and no logger.
smoke: build
	@$(PYTHON) scripts/smoke.py $(SMLQ_BIN) $(VERSION)

docker-up:
	$(DOCKER) up -d

# --profile '*': a down without it leaves every profiled server running (Docker, Use service profiles).
docker-down:
	$(DOCKER) --profiles-all down

docker-logs:
	$(DOCKER) --profiles-all logs -f --tail=200 $(DOCKER_SERVICE)

docker-shell:
	$(DOCKER) exec $(DOCKER_SERVICE) bash

# The first login needs a TTY and the bot stopped, so two TDLib instances never share the session directory
# (DEPLOYMENT, First-time login): stop, run the image's entrypoint once interactively, start the service again.
# Not under DOCKER_FLAVOUR=dev: its `command: bash` would open a shell instead of the bot.
docker-login:
	@if [ "$(DOCKER_FLAVOUR)" = dev ]; then echo "login runs the bot's entrypoint, not bash: make docker-login DOCKER_FLAVOUR=prod (or no DOCKER_FLAVOUR)"; exit 2; fi
	$(DOCKER) stop $(DOCKER_SERVICE)
	$(DOCKER) run --rm --no-deps -it $(DOCKER_SERVICE)
	$(DOCKER) up -d

# Renders the merged model of DOCKER_LLM + DOCKER_FLAVOUR without starting anything.
docker-config:
	$(DOCKER) config

docker-check:
	@$(PYTHON) scripts/compose.py check

# One service alone, for running the bot outside Compose against it. Naming a service on the command line makes
# Compose enable its profile itself (Docker, Use service profiles), so the bare graph plus the name is enough: no
# overlay, no depends_on, nothing else started. Under the bare graph neither publishes a port on the host — the
# bot reaches them over smlq-net by service name; use DOCKER_FLAVOUR=dev when the host must reach them too.
# docker-llm: DOCKER_GPU=1 picks the CUDA server, the CPU one by default; the GGUFs come from the `models`
# volume (make docker-models); under dev its port is published on 127.0.0.1:6969.
docker-llm:
	$(DOCKER) up -d $(if $(DOCKER_GPU),llama-server-gpu,llama-server-cpu)

# docker-models: load the GGUFs from ./data/llm into the `models` volume — once per host. Through the Docker API
# (tar over stdin), not a bind: the daemon resolves binds against its own filesystem and cannot see a checkout on a
# network share. The volume is what every profile mounts, so this is the one step the servers need before the first
# `make docker-llm`; verify the hashes it prints against DEPLOYMENT, Profiles.
# Two streams, one volume: the GGUFs (from MODELS_SRC, several GB, once per host) and the chat template the
# servers apply (docker/gemma-chat-template.jinja, small — resend it whenever it changes).
MODELS_SRC ?= data/llm
docker-models:
	@ls "$(MODELS_SRC)"/*.gguf >/dev/null 2>&1 || { echo "no .gguf in $(MODELS_SRC)"; exit 2; }
	tar -C "$(MODELS_SRC)" -cf - -- *.gguf | docker run --rm -i -v ${COMPOSE_PROJECT}_models:/m alpine:3.21 sh -c \
		'tar -xf - -C /m && cd /m && sha256sum *.gguf'
	tar -C docker -cf - -- gemma-chat-template.jinja | docker run --rm -i -v ${COMPOSE_PROJECT}_models:/m alpine:3.21 \
		sh -c 'tar -xf - -C /m'
	@echo "loaded into ${COMPOSE_PROJECT}_models; compare the GGUF hashes with docs/DEPLOYMENT.md (Profiles), then restart the servers"

# docker-wiremock: the WireMock double alone, for driving dist/<preset>/bin/smlq_sfw from the host against it.
# DOCKER_FLAVOUR defaults to dev because that override is what publishes http-mock on 127.0.0.1:8080 — the bare graph
# only exposes it on the Compose network, where a host binary cannot reach it. Point llm.endpoint at
# http://127.0.0.1:8080 for the duration.
docker-wiremock:
	$(DOCKER) --flavour=$(or $(DOCKER_FLAVOUR),dev) up -d http-mock
