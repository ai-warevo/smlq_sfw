# Dependencies and the build: the Conan inputs, the two stamps, configure, build and test — common targets, run by
# CI and locally. Reads PRESET, PYTHON, BUILD_TYPE, DEPS_STAMP and CONFIGURE_STAMP from the root Makefile; ci.mk
# reads the Conan variables defined here.

# ── Toolchains & Conan ──
# Sanitizer presets keep their suffix: their Conan profiles include the base profile and instrument the first-party
# libraries, so the sanitizers see inside aw::tpl and aw::tobus. The fuzz preset keeps its suffix too: its profile is
# the clang-22-libstdcxx closure (the libFuzzer runtime is built against libstdc++), under its own name (FUZZING).
CONAN_PROFILE := $(if $(filter %-asan %-tsan %-fuzz,$(PRESET)),$(PRESET),$(subst .,-,$(basename $(subst -,.,$(PRESET)))))
CONAN_PROFILE_PATH := conan/profiles/$(CONAN_PROFILE)
CONAN_ARGS    = --profile=$(CONAN_PROFILE_PATH) --build-type=$(BUILD_TYPE)
CONAN_DEPS_BUILD ?= missing
CONAN_FILE       ?= conan/conanfile.py
CONAN_LOCK       ?= conan/conan.lock

.PHONY: create-deps ext-deps install deps configure build test ctest-only

# The first-party libraries, packaged from the sibling checkouts; `install` runs it once they are cloned.
# make create-deps PRESET=gcc-15-debug
create-deps:
	$(PYTHON) scripts/deps.py create $(CONAN_ARGS) ../tpl ../tobus

# The first-party recipes under conan/recipes/: `-printf '%h\0'` hands scripts/deps.py the directory holding each
# conanfile.py, NUL-separated, so a directory name with a space or a `;` stays one argument.
# make ext-deps PRESET=gcc-15-debug
ext-deps:
	@if [ -z "$$(find conan/recipes -mindepth 2 -maxdepth 2 -name conanfile.py -print -quit)" ]; then \
		echo "No local Conan recipes found"; \
	else \
		find conan/recipes -mindepth 2 -maxdepth 2 -name conanfile.py -printf '%h\0' \
			| xargs -0 -r $(PYTHON) scripts/deps.py create $(CONAN_ARGS); \
	fi

# make install PRESET=clang-22-libcxx-debug
install:
	@$(PYTHON) scripts/siblings.py
	"$(MAKE)" create-deps

# make deps PRESET=clang-22-libcxx-debug
# make deps PRESET=gcc-15-debug
deps: $(DEPS_STAMP)

$(DEPS_STAMP): $(CONAN_FILE) $(CONAN_LOCK) $(CONAN_PROFILE_PATH)
	@"$(MAKE)" install
	@$(PYTHON) scripts/deps.py install $(CONAN_ARGS) --file=$(CONAN_FILE) --lockfile=$(CONAN_LOCK) \
		--build=$(CONAN_DEPS_BUILD) --output=build/$(PRESET) --preset=$(PRESET)
	@touch $@

# Every CMakeLists.txt at any depth: a source added to a domain's list must reconfigure the preset, or clang-tidy
# reads a stale compile_commands.json for it.
CMAKE_SOURCES   := CMakeLists.txt $(shell find lib app -name CMakeLists.txt 2>/dev/null)
$(CONFIGURE_STAMP): $(DEPS_STAMP) CMakePresets.json $(CMAKE_SOURCES)
	cmake --preset $(PRESET)
	@touch $@

# make configure PRESET=clang-22-libcxx-debug
configure: $(CONFIGURE_STAMP)

# make build PRESET=clang-22-libcxx-debug
# make build PRESET=gcc-15-release
build: $(CONFIGURE_STAMP)
	cmake --build --preset $(PRESET) --config $(BUILD_TYPE) --parallel
	cmake --install build/$(PRESET) --config $(BUILD_TYPE) --prefix dist/$(PRESET)

# make test PRESET=gcc-15-debug
# make test PRESET=clang-22-libcxx-debug CTEST_ARGS='-R brain'
test: build
	@"$(MAKE)" ctest-only

# make ctest-only PRESET=clang-22-libcxx-debug CTEST_ARGS='-R <regex>'
ctest-only:
	ctest --preset $(PRESET) -C $(BUILD_TYPE) --output-on-failure --no-tests=error $(CTEST_JOBS) $(CTEST_ARGS)
