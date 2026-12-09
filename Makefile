VERSION := $(shell cat VERSION)
# The default follows the host, like PYTHON below: msvc-debug needs cl and the msvc Conan profile, which do not exist
# on Linux, and clang-22-libcxx-debug needs clang-22, which does not exist on Windows. Every command still takes
# PRESET=<preset>; this is what a bare `make build` resolves to.
PRESET  ?= $(if $(filter Windows_NT,$(OS)),msvc-debug,clang-22-libcxx-debug)

# ── Common toolchain, dependency, build and test inputs ──
# The multi-step recipes (deps, lint, local-lock, coverage, smoke) are Python 3 standard-library scripts under scripts/.
# This is the interpreter that runs them: python3 on Linux, python on Windows, where python3 does not exist.
PYTHON ?= $(if $(filter Windows_NT,$(OS)),python,python3)

# Debug for every preset but *-release: what Conan's --build-type and CMake's --config are given.
BUILD_TYPE    := $(if $(filter %-release,$(PRESET)),Release,Debug)

# The stamps and the installed executable live here, not in the module that makes them, so every module derives the
# same paths from PRESET; the rules behind the stamps are mk/build.mk's.
DEPS_STAMP      := build/$(PRESET)/.deps.stamp
CONFIGURE_STAMP := build/$(PRESET)/.configure.stamp
# The installed executable of the current preset (relative to the repository root; `./` so a shell never consults PATH).
SMLQ_BIN         := $(if $(filter Windows_NT,$(OS)),,./)dist/$(PRESET)/bin/smlq_sfw$(if $(filter Windows_NT,$(OS)),.exe)

# ── Compose scenario inputs ──
# Read by the local-docker-*, local-wiremock-* and prod-* targets in mk/local.mk and mk/prod.mk; CI reads none of
# them. scripts/compose.py turns them into -f files and --profile flags: COMPOSE_LLM=<cpu|gpu|integration> adds that
# server and makes the bot wait for it (integration is the WireMock double, local only); COMPOSE_OBS=1 adds the
# observability profile (Prometheus + Grafana over the bot's /metrics) beside either of those; COMPOSE_GPU=1 picks
# the CUDA server for the llm targets; COMPOSE_SERVICE is the container logs/shell/login act on.
COMPOSE_LLM        ?=
COMPOSE_OBS        ?=
COMPOSE_SERVICE    ?= smlq_sfw
COMPOSE_GPU        ?=
# The `name:` of docker/compose.yml; its volumes are <project>_<name>, which local-docker-models mounts by hand.
COMPOSE_PROJECT    ?= smlq
COMPOSE_MODELS_SRC ?= data/llm
# The app's second config source (`--config` > SMLQ_CONFIG_PATH > ./config.json): local-docker-all forwards it into the
# development container, as a path inside the mounted tree, so the container's bot can read a second file.
SMLQ_CONFIG_PATH   ?=

.DEFAULT_GOAL := help

# One module per group of zones (docs/DEVELOPMENT.md, Targets are grouped by ownership), each with its own .PHONY
# line. The root defines everything a module reads before the includes, so a `:=` in a module sees the value the
# single file used to give it. build.mk comes first: ci.mk reads its Conan variables. Recipes that call $(MAKE) name
# targets across modules freely — they run after every file has been read.
include mk/build.mk
include mk/quality.mk
include mk/local.mk
include mk/prod.mk
include mk/ci.mk

.PHONY: help
# The zones are the ones docs/DEVELOPMENT.md names: common targets run in CI and locally, ci-* only in the pipeline,
# local-* on a developer's box, prod-* against the production Compose scenario. One line per target.
# make help
help:
	@echo "smlq_sfw Makefile (v$(VERSION), default PRESET=$(PRESET))"
	@echo ""
	@echo "Common — CI and local:"
	@echo "  make deps / ext-deps         Install the Conan dependencies for PRESET (cached ones; the local recipes)"
	@echo "  make configure / build       Configure; build and install into dist/<preset>"
	@echo "  make test / ctest-only       Run the ctest suite (test builds first; ctest-only runs the binaries as they are)"
	@echo "  make format                  Rewrite every C/C++ file with clang-format"
	@echo "  make lint                    scripts' unit tests, then clang-format check and clang-tidy ($(LINT_PRESET)); LINT_SKIP=1 without the tools"
	@echo "  make docs                    Render the per-file @file blocks into build/doxygen/html/ with Doxygen (no PRESET; local only)"
	@echo "  make rules-check             Fail when docs/DOMAIN_RULES.md is stale or cites a test case that no longer exists"
	@echo "  make debt-check              Fail when docs/DEBT.md is out of date with a ponytail: marker in app/ or lib"
	@echo "  make docs-check              Fail when a docs page is unindexed, a target undocumented or a link broken"
	@echo "  make lines-check             Fail when a C++ file under app/ or lib/ is over 500 lines (headers included)"
	@echo "  make smoke                   Start the installed dist/<preset>/bin/smlq_sfw with --version and --help (no credentials)"
	@echo "  make asan / tsan             Build and run the tests under ASan+UBSan ($(ASAN_PRESET)) / TSan ($(TSAN_PRESET))"
	@echo "  make coverage                Build, test, and write the coverage report ($(COVERAGE_PRESET))"
	@echo ""
	@echo "CI — read-only checks that never update anything:"
	@echo "  make ci-lock-check           Fail when conan/conan.lock is out of date with conanfile.py"
	@echo "  make ci-docker-check         Fail when a compose file breaks a rule: unpinned image, depends_on outside its fragment, a scenario that adds a service"
	@echo "  make tdlib-pin               Show how far the TDLib pin is behind upstream (needs the network; never in the gate)"
	@echo ""
	@echo "Local developer loop:"
	@echo "  make local-quick DOMAIN=<d>  Build and run one domain's tests: core|platform|qr|telemetry|llm|storage|channel_tg|brain|app"
	@echo "  make local-gate              Commit gate: format, lines-check, test, lint, rules-check, debt-check, docs-check"
	@echo "  make local-run               deps -> build -> install -> start dist/<preset>/bin/smlq_sfw"
	@echo "  make local-lock              Refresh conan/conan.lock with Conan --update (run make deps first); commit the result"
	@echo "  make local-update-deps       Pull ../tpl and ../tobus, drop their Conan packages, and make deps again"
	@echo "  make local-clean             Remove build/, dist/, and coverage artifacts"
	@echo ""
	@echo "Local Compose — the development container (dev build, source mounted, bash):"
	@echo "  make local-docker-up         Up; COMPOSE_LLM=<cpu|gpu|integration> adds that server and makes the container wait for it"
	@echo "  make local-docker-all        Up and the bot inside the development container (COMPOSE_LLM=<cpu|gpu> COMPOSE_OBS=1)"
	@echo "  make local-docker-down       Stop every local service of every profile, the WireMock double included"
	@echo "  make local-docker-logs       Follow COMPOSE_SERVICE's logs (default smlq_sfw)"
	@echo "  make local-docker-shell      bash in the development container"
	@echo "  make local-docker-config     Render the merged model (same COMPOSE_* variables), without starting anything"
	@echo "  make local-docker-llm        Start only the model server, for a bot run on the host; COMPOSE_GPU=1 for CUDA"
	@echo "  make local-docker-models     Load the GGUFs from ./data/llm into the models volume (once per host); prints their SHA-256"
	@echo "  make local-docker-obs        Prometheus + Grafana alone, for a bot run on the host (make local-run)"
	@echo "  make local-stack             The host-run bot with its sidecars: local-docker-llm (local-wiremock-up with COMPOSE_LLM=integration), local-docker-obs with COMPOSE_OBS=1, then local-run"
	@echo ""
	@echo "Local WireMock — a bot on the host against the double:"
	@echo "  make local-wiremock-up       http-mock alone on 127.0.0.1:8080"
	@echo ""
	@echo "Production Compose — the release image, read-only, restart always (same COMPOSE_* variables; integration is refused):"
	@echo "  make prod-up / prod-down / prod-logs / prod-shell / prod-config / prod-llm / prod-models   As their local-docker-* counterparts"
	@echo "  make prod-login              First login: stop the bot, run its entrypoint once with a TTY, start it again"
	@echo ""
	@echo "Scenarios and their files: docs/DOCKER.md. Variables: docs/DEVELOPMENT.md."
