VERSION := $(shell cat VERSION)
# The default follows the host, like PYTHON below: msvc-debug needs cl and the msvc Conan profile, which do not exist
# on Linux, and clang-22-libcxx-debug needs clang-22, which does not exist on Windows. Every command still takes
# PRESET=<preset>; this is what a bare `make build` resolves to.
PRESET  ?= $(if $(filter Windows_NT,$(OS)),msvc-debug,clang-22-libcxx-debug)

# ── Common toolchain, dependency, build and test inputs ──
# The multi-step recipes (deps, lint, lock, coverage, smoke) are Python 3 standard-library scripts under scripts/.
# This is the interpreter that runs them: python3 on Linux, python on Windows, where python3 does not exist.
PYTHON ?= $(if $(filter Windows_NT,$(OS)),python,python3)

# ── Toolchains & Conan ──
# Sanitizer presets keep their suffix: their Conan profiles include the base profile and instrument first-party libraries.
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
LINT_SKIP    ?=
# EXCLUDE_FROM_ALL targets must be listed here or their sources are never linted; the lint recipe checks it.
LINT_TARGETS ?= all smlq_sfw_tdlib_leak_probe
# Empty means serial. Test cases of one binary never overlap (RESOURCE_LOCK); binaries run side by side.
CTEST_JOBS   ?= --parallel

# ── Compose scenario inputs ──
# These variables belong to local/prod Compose targets. COMPOSE_LLM selects cpu, gpu, or integration;
# COMPOSE_OBS adds the observability profile.
COMPOSE_LLM        ?=
COMPOSE_OBS        ?=
COMPOSE_SERVICE    ?= smlq_sfw
COMPOSE_GPU        ?=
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

.PHONY: help deps ext-deps local-format lint configure build test asan tsan coverage local-clean install local-update-deps create-deps ctest-only local-quick local-gate smoke local-run local-lock ci-lock-check rules-check \
        ci-docker-check local-docker-up local-docker-down local-docker-logs local-docker-shell local-docker-config local-docker-llm local-docker-models local-wiremock-up \
        prod-up prod-down prod-logs prod-shell prod-login prod-config prod-llm prod-models

help:
	@echo "smlq_sfw Makefile (v$(VERSION), default PRESET=$(PRESET))"
	@echo ""
	@echo "Common: deps ext-deps format lint configure build test smoke coverage asan tsan rules-check"
	@echo "CI: ci-lock-check ci-docker-check"
	@echo "Local Compose: local-docker-up/down/logs/shell/config/llm/models"
	@echo "Local WireMock: local-wiremock-up"
	@echo "Production Compose: prod-up/down/logs/shell/config/llm/models"
	@echo "See docs/DEVELOPMENT.md and docs/DEPLOYMENT.md for scenario variables."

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
LOCK_ARGS = --file=$(CONAN_FILE) --profile=$(CONAN_PROFILE_PATH) --build-type=$(BUILD_TYPE) \
            --out=build/$(PRESET)/conan.lock.fresh --committed=$(CONAN_LOCK) --preset=$(PRESET) \
            $(foreach req,$(FIRST_PARTY_REQUIRES),--strip="$(req)")

local-lock: $(DEPS_STAMP)
	$(PYTHON) scripts/lock.py create $(LOCK_ARGS)

ci-lock-check:
	@$(PYTHON) scripts/lock.py check $(LOCK_ARGS)

rules-check:
	@$(PYTHON) scripts/gen_domain_rules.py --check

local-format:
	@if [ -n "$(CPP_FILES)" ]; then $(CLANG_FORMAT) -i $(CPP_FILES); fi

lint:
	@$(PYTHON) -m unittest discover -s scripts/tests
	@$(PYTHON) scripts/lint.py --make="$(MAKE_COMMAND)" --preset=$(LINT_PRESET) --targets $(LINT_TARGETS) \
		--clang-format=$(CLANG_FORMAT) --clang-tidy=$(CLANG_TIDY) --clangxx=$(CLANGXX) \
		$(if $(filter 1,$(LINT_SKIP)),--skip-if-missing) \
		--format-files $(CPP_FILES) --sources $(LINT_SOURCE_FILES) --twins $(OTHER_OS_TWIN_SOURCES)

CONFIGURE_STAMP := build/$(PRESET)/.configure.stamp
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

local-gate:
	"$(MAKE)" local-format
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
local-docker-up:
	$(LOCAL_COMPOSE) up -d

local-docker-down:
	$(LOCAL_COMPOSE) --profiles-all down

local-docker-logs:
	$(LOCAL_COMPOSE) --profiles-all logs -f --tail=200 $(COMPOSE_SERVICE)

local-docker-shell:
	$(LOCAL_COMPOSE) exec $(COMPOSE_SERVICE) bash

local-docker-config:
	$(LOCAL_COMPOSE) config

local-docker-llm:
	$(LOCAL_COMPOSE) up -d $(if $(COMPOSE_GPU),llama-server-gpu,llama-server-cpu)

local-docker-models:
	@ls "$(COMPOSE_MODELS_SRC)"/*.gguf >/dev/null 2>&1 || { echo "no .gguf in $(COMPOSE_MODELS_SRC)"; exit 2; }
	tar -C "$(COMPOSE_MODELS_SRC)" -cf - -- *.gguf | docker run --rm -i -v $(COMPOSE_PROJECT)_models:/m alpine:3.21 sh -c \
		'tar -xf - -C /m && cd /m && sha256sum *.gguf'
	tar -C docker -cf - -- gemma-chat-template.jinja | docker run --rm -i -v $(COMPOSE_PROJECT)_models:/m alpine:3.21 \
		sh -c 'tar -xf - -C /m'
	@echo "loaded into $(COMPOSE_PROJECT)_models; compare hashes with docs/DEPLOYMENT.md, then restart the servers"

local-wiremock-up:
	$(PYTHON) scripts/compose.py run --scenario=local-wiremock --llm=integration up -d http-mock

# ── Production Compose ──
prod-up:
	$(PROD_COMPOSE) up -d

prod-down:
	$(PROD_COMPOSE) --profiles-all down

prod-logs:
	$(PROD_COMPOSE) --profiles-all logs -f --tail=200 $(COMPOSE_SERVICE)

prod-shell:
	$(PROD_COMPOSE) exec $(COMPOSE_SERVICE) bash

prod-login:
	$(PROD_COMPOSE) stop $(COMPOSE_SERVICE)
	$(PROD_COMPOSE) run --rm --no-deps -it $(COMPOSE_SERVICE)
	$(PROD_COMPOSE) up -d

prod-config:
	$(PROD_COMPOSE) config

prod-llm:
	$(PROD_COMPOSE) up -d $(if $(COMPOSE_GPU),llama-server-gpu,llama-server-cpu)

prod-models:
	@$(MAKE) local-docker-models
