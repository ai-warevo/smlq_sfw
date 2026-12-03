VERSION := $(shell cat VERSION)
PRESET  ?= msvc-debug

# ── Toolchains & Conan ──
CONAN_PROFILE := $(subst .,-,$(basename $(subst -,.,$(PRESET))))
CONAN_PROFILE_PATH := conan/profiles/$(CONAN_PROFILE)
BUILD_TYPE    := $(if $(filter %-release,$(PRESET)),Release,Debug)
CONAN_DEPS_BUILD ?= never
CONAN_FILE       ?= conan/conanfile.py
CONAN_LOCK       ?= conan/conan.lock
EXT_RECIPES   := $(patsubst %/,%,$(dir $(wildcard conan/recipes/*/conanfile.py)))

# ── Format & Lint ──
CLANG_FORMAT ?= clang-format-22
CLANG_TIDY   ?= clang-tidy-22
LINT_PRESET  ?= clang-22-libcxx-debug
CLANG_TIDY_WARNINGS_AS_ERRORS ?= --warnings-as-errors='*'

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
GCOVR_OPTS      ?= --gcov-ignore-errors=no_working_dir_found --exclude-unreachable-branches --exclude-throw-branches --print-summary

GCOVR_FILTER_ARGS  := $(foreach f,$(GCOVR_FILTERS),--filter '$(CURDIR)/$(f)')
GCOVR_EXCLUDE_ARGS := $(foreach e,$(GCOVR_EXCLUDES),--exclude '$(CURDIR)/$(e)')

# ── File discovery (deferred evaluation) ──
CPP_DIRS         := app lib
CPP_EXTS         := cpp cxx c hpp hxx h
CPP_FIND_ARGS    := $(patsubst %,-o -name '*.%',$(CPP_EXTS))
CPP_FILES        = $(shell find $(CPP_DIRS) -type f \( -false $(CPP_FIND_ARGS) \) 2>/dev/null)
CPP_SOURCE_FILES = $(shell find $(CPP_DIRS) -type f \( -name '*.cpp' -o -name '*.cxx' -o -name '*.c' \) 2>/dev/null)

.PHONY: help deps ext-deps format lint build test asan tsan coverage clean install update-deps create-deps ctest-only run

help:
	@echo "smlq_sfw Makefile (v$(VERSION), default PRESET=$(PRESET))"
	@echo ""
	@echo "Targets:"
	@echo "  make help      Show this help message"
	@echo "  make deps      Install cached Conan dependencies for PRESET"
	@echo "  make ext-deps  Build local external Conan recipes for PRESET"
	@echo "  make format    Format all C/C++ files with clang-format"
	@echo "  make lint      Run clang-format check and clang-tidy ($(LINT_PRESET))"
	@echo "  make build     Configure, build, and install into dist/<preset>"
	@echo "  make test      Run ctest suite (uses PRESET)"
	@echo "  make asan      Build and run tests with ASan + UBSan ($(ASAN_PRESET))"
	@echo "  make tsan      Build and run tests with TSan ($(TSAN_PRESET))"
	@echo "  make coverage  Build, test, and generate coverage report ($(COVERAGE_PRESET))"
	@echo "  make clean     Remove build/, dist/, and coverage artifacts"

create-deps:
	conan create ../tpl -pr:a=$(CONAN_PROFILE_PATH) -s build_type=$(BUILD_TYPE) --build=missing
	conan create ../tobus -pr:a=$(CONAN_PROFILE_PATH) -s build_type=$(BUILD_TYPE) --build=missing

ext-deps:
	@if [ -z "$(EXT_RECIPES)" ]; then echo "No local Conan recipes found"; exit 0; fi
	@set -e; for recipe in $(EXT_RECIPES); do \
		conan create $$recipe -pr:a=$(CONAN_PROFILE_PATH) -s build_type=$(BUILD_TYPE) --build=missing; \
	done

install:
	@if [ ! -d "../tpl" ]; then git clone https://github.com/ai-warevo/tpl.git ../tpl; fi
	@if [ ! -d "../tobus" ]; then git clone https://github.com/ai-warevo/tobus.git ../tobus; fi
	"$(MAKE)" create-deps

DEPS_STAMP := build/$(PRESET)/.deps.stamp

deps: $(DEPS_STAMP)

# Stamp keeps build/test from re-running conan create/install; re-run `make deps` (or touch inputs) to refresh.
$(DEPS_STAMP): $(CONAN_FILE) $(CONAN_LOCK) $(CONAN_PROFILE_PATH)
	@"$(MAKE)" install
	@mkdir -p build/$(PRESET)
	@conan install $(CONAN_FILE) --lockfile=$(CONAN_LOCK) --lockfile-partial -pr:a=$(CONAN_PROFILE_PATH) -s build_type=$(BUILD_TYPE) --output-folder=build/$(PRESET) --build=$(CONAN_DEPS_BUILD) || \
	(echo ""; echo "Package installation failed for PRESET=$(PRESET). If the remote has no matching binary, use --build=missing or build the dependency recipe explicitly."; exit 1)
	@touch $(DEPS_STAMP)

update-deps:
	rm -f $(DEPS_STAMP)
	rm -f build/*/.deps.stamp
	cd ../tpl && git pull
	cd ../tobus && git pull
	conan remove "aw_tpl/*" -c
	conan remove "aw_tobus/*" -c
	"$(MAKE)" deps

format:
	@if [ -n "$(CPP_FILES)" ]; then $(CLANG_FORMAT) -i $(CPP_FILES); fi

lint:
	@set -e; \
	if ! command -v $(CLANG_FORMAT) >/dev/null 2>&1 || ! command -v $(CLANG_TIDY) >/dev/null 2>&1; then \
		if [ "$$CI" = "true" ]; then \
			echo "ERROR: $(CLANG_FORMAT) or $(CLANG_TIDY) not found in CI"; \
			exit 1; \
		fi; \
		echo "SKIP: lint tools not found"; \
		exit 0; \
	fi; \
	"$(MAKE)" build PRESET=$(LINT_PRESET); \
	if [ -n "$(CPP_FILES)" ]; then $(CLANG_FORMAT) --dry-run --Werror $(CPP_FILES); fi; \
	if [ -n "$(CPP_SOURCE_FILES)" ]; then $(CLANG_TIDY) -p build/$(LINT_PRESET) $(CLANG_TIDY_WARNINGS_AS_ERRORS) $(CPP_SOURCE_FILES); fi

build: $(DEPS_STAMP)
	rm -f CMakeUserPresets.json
	cmake --preset $(PRESET)
	cmake --build --preset $(PRESET) --config $(BUILD_TYPE) --parallel
	cmake --install build/$(PRESET) --config $(BUILD_TYPE) --prefix dist/$(PRESET)

test: build
	@"$(MAKE)" ctest-only

ctest-only:
	ctest --preset $(PRESET) -C $(BUILD_TYPE) --output-on-failure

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
	@command -v gcovr >/dev/null 2>&1 || { echo "ERROR: gcovr not found"; exit 1; }
	@command -v $(GCOV) >/dev/null 2>&1 || { echo "ERROR: $(GCOV) not found"; exit 1; }
	"$(MAKE)" build PRESET=$(COVERAGE_PRESET)
	find build/$(COVERAGE_PRESET) -name '*.gcda' -delete
	"$(MAKE)" ctest-only PRESET=$(COVERAGE_PRESET)
	cmake -E rm -rf $(COVERAGE_HTML) $(COVERAGE_XML)
	cmake -E make_directory $(COVERAGE_HTML)
	gcovr -r . build/$(COVERAGE_PRESET) --gcov-executable $(GCOV) $(GCOVR_FILTER_ARGS) $(GCOVR_EXCLUDE_ARGS) $(GCOVR_OPTS) --xml $(COVERAGE_XML) --html-details $(COVERAGE_HTML)/index.html
	@echo "✓ Coverage report: $(COVERAGE_HTML)/index.html"

clean:
	cmake -E rm -rf build dist $(COVERAGE_HTML) $(COVERAGE_XML)

run: build
	@set -a; \
	[ -f .env ] && . ./.env; \
	set +a; \
	if [ "$$OS" = "Windows_NT" ]; then \
		./dist/$(PRESET)/bin/smlq_sfw.exe; \
	else \
		./dist/$(PRESET)/bin/smlq_sfw; \
	fi
