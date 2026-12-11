# AGENTS.md

smlq_sfw is a modular C++23 Telegram bot. This file routes: it keeps the rules that are always in force and points at the document that owns each topic in full. Read the routed document before changing what it describes.

## Start here

| The change… | Read first |
|---|---|
| touches `lib/` or `app/` | [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) — layers, event flow, domain boundaries, constructor injection; then [docs/CODING_CONVENTIONS.md](docs/CODING_CONVENTIONS.md) |
| changes who may talk to the bot, what is filtered, rate-limited or refused | [docs/DOMAIN_RULES.md](docs/DOMAIN_RULES.md) — binding, by `RULE-*` ID |
| touches `CMakeLists.txt`, `cmake/`, `CMakePresets.json`, `conan/`, `Makefile`, `mk/`, `scripts/` | [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md) (toolchains, lock, warnings), [docs/ARCHITECTURE.md § Build and Test](docs/ARCHITECTURE.md#build-and-test), [docs/DEPENDENCIES.md](docs/DEPENDENCIES.md); for the Compose targets also [docs/DOCKER.md](docs/DOCKER.md) |
| touches `docker/compose*.yml`, `docker/`, `.github/workflows/` | [docs/DOCKER.md](docs/DOCKER.md) (the graph, scenarios, profiles), [docs/DEPLOYMENT.md](docs/DEPLOYMENT.md) (production, login, proxy, session), [docs/ARCHITECTURE.md § Build and Test](docs/ARCHITECTURE.md#build-and-test) (what is pinned and what floats) |
| changes how the bot is run locally — the development container, the WireMock double, a host-run bot against a container | [docs/LOCAL.md](docs/LOCAL.md) |
| adds or changes a config key | [docs/CONFIGURATION.md](docs/CONFIGURATION.md) § Adding a setting |
| touches logging, metrics, `/health`, `/metrics`, CLI flags, exit codes | [docs/CODING_CONVENTIONS.md](docs/CODING_CONVENTIONS.md) § Logging / Metrics, [docs/ARCHITECTURE.md § Observability](docs/ARCHITECTURE.md#observability), [docs/RUNTIME.md](docs/RUNTIME.md) |
| touches the conversation store, the prompt builder or retention | [docs/MEMORY.md](docs/MEMORY.md) |
| touches `lib/shared/platform` or anything that needs a POSIX/Win32 header | [docs/CODING_CONVENTIONS.md § Compiler-specific behaviour](docs/CODING_CONVENTIONS.md#compiler-specific-behaviour), [docs/ARCHITECTURE.md § Build and Test](docs/ARCHITECTURE.md#build-and-test) (OS primitives) |
| touches `channel_tg` (TDLib) | [docs/ARCHITECTURE.md § Domain Boundaries](docs/ARCHITECTURE.md#domain-boundaries) and the non-negotiables below |
| concerns a phase, a planned module, or a limit a future phase will impose | that phase's plan `todo/mvp_<phase>.md` — [docs/ROADMAP.md](docs/ROADMAP.md) indexes them |
| is a task, a commit or a pull request | § Task loop below, [docs/CONTRIBUTING.md](docs/CONTRIBUTING.md) |
| touches `../tpl`, `../tobus`, `../.github` or `../td` | § Repository access boundaries below |

## Repository layout

```
app/              executable: app.cpp = CLI bootstrap (run(argv)); runtime.cpp = the composition root
                  (run_configured, host-agnostic: a TUI/GUI/library host calls it with its own StopSource)
lib/core/         contracts: interfaces, events, types, error codes, config. Links nothing smlq_sfw::.
lib/shared/       leaf utilities, link nothing smlq_sfw::: platform (OS primitives, one trio per feature,
                  include/platform/<name>.hpp + src/{posix,win32}/<name>.cpp), qr (QR Code encoder)
lib/infra/        implementations behind a core interface, never on the bus: telemetry (logging, metrics,
                  health), llm (the llama.cpp HTTP adapter), storage (the one SQLite conversation store). A module
                  arrives with the phase that first calls it, never ahead of it as a stub
lib/domains/      isolated from one another, each reached only through core contracts: channel_tg (TDLib ↔ IChannel),
                  brain (business logic orchestrator), tools (the tool registry, validation and execution behind
                  core::IToolExecutor)
docs/             architecture, conventions, rules — what is built and binding; ROADMAP.md indexes the phase plans
todo/             what is next: backlog tasks `NNN-*.md` (one commit each) and phase plans `mvp_<phase>.md`
scripts/          Python 3 standard-library helpers for the Makefile's multi-step targets (deps, lint, lock, coverage, smoke,
                  compose, rules, debt — the generators and checkers behind docs/DOMAIN_RULES.md and docs/DEBT.md)
mk/               the Makefile's modules, one per zone: build.mk, quality.mk, local.mk (the developer loop and the
                  local Compose targets), prod.mk, ci.mk — the root Makefile keeps the shared variables and help
                  and includes them (DEVELOPMENT § Build loop)
docker/           the Compose graph: compose.yml (the base), the scenario overlays (local, local-wiremock, prod),
                  profiles/ (the depends_on fragments), the dev and CI Dockerfiles (DOCKER § Compose services)
tools/            outside the build: the agent and ComfyUI specs, wiremock/ (mappings + __files for the http-mock
                  test double, LOCAL § Test double for HTTP services) and evals/ (the AI eval datasets, EVALS)
```

The folder under `lib/` **is** the layer, and the layer **is** the dependency rule:

| Layer | Module | May link (`smlq_sfw::`) |
|---|---|---|
| `core` | `core` | nothing |
| `shared` | `platform`, `qr` | nothing |
| `infra` | `telemetry` | `core`, `shared`, `infra` |
| `domains` | `channel_tg`, `brain`, `tools` | `core`, `shared`, `infra` — **never another `domains/` module** |

Where new code goes: a contract another module implements → `core/`; a dependency-free capability → `shared/`; an implementation of a `core` interface → `infra/`; anything that publishes or subscribes on `IEventBus` → `domains/`. `aw_smlq_sfw__check_domain_graph()` (root `CMakeLists.txt`) fails the configure on any edge outside this table, so the rule is enforced, not remembered. Each file's role is its own `/** @file */` block; `make docs` renders the tree into `build/doxygen/html/` ([§ Comments](#comments)).

## Repository access boundaries

- `../tpl` (`aw::tpl`) and `../tobus` (`aw::tobus`) are editable sibling repositories. The agent may read and modify their source files when the task requires it.
- Commits and pushes to `../tpl` or `../tobus` require explicit user approval immediately before the operation.
- `../.github` (`ai-warevo/.github`) holds the reusable workflows this repository's CI calls (`reusable__common__build_cpp23.yml`, `reusable__common__sanitizers_cpp23.yml`, …). The agent may read it freely and modify it when a CI change needs a new reusable input or step; prefer what the existing inputs already do (`test_cmd: make test && make smoke` needs no change). It is shared by every ai-warevo repository: a new input keeps a backward-compatible default, and it must be on its `main` before a workflow here references it.
- Commits and pushes to `../.github` require explicit user approval immediately before the operation.
- `../td` is a foreign repository. The agent may read its source while working on Telegram TD/TDLib integration, but must never edit, commit, or push changes there.

## Commands

Pass `PRESET=<preset>` explicitly on every command. The Makefile's default follows the host — `msvc-debug` on Windows, `clang-22-libcxx-debug` elsewhere — so a bare `make build` resolves to a preset that exists on the machine that runs it; the explicit form is still what the examples use, because a shell's history outlives the machine.

```sh
make local-quick DOMAIN=brain PRESET=clang-22-libcxx-debug   # inner loop: build and run one domain's tests
make local-gate  PRESET=clang-22-libcxx-debug                # commit gate: format, lines-check, build, all tests, lint, rules-check, debt-check, docs-check
make format | build | test | lint                      # the gate's steps, one by one
make local-run PRESET=<preset>                               # deps → build → install to dist/<preset>/ → start that binary
make smoke                                             # start the installed binary with --version (no credentials)
make asan && make tsan                                 # sanitizer trees (gcc-15; Linux only)
make fuzz                                              # bounded libFuzzer smoke (Linux; see § Task loop)
```

Lint runs on the Linux clang-22 toolchain only; on Windows `LINT_SKIP=1` (`make local-gate PRESET=msvc-debug LINT_SKIP=1`) is the explicit opt-out, and the change is linted for the first time in CI — format it first or run the gate on Linux before pushing. `make asan`, `make tsan` and `make coverage` are `gcc-15-*` presets and do not exist on Windows. The toolchain matrix and what each preset covers: [docs/DEVELOPMENT.md § Toolchains](docs/DEVELOPMENT.md#toolchains).

## Task loop

Backlog tasks are `todo/NNN-*.md`. One task = one commit; never batch tasks and never commit half a task.

1. Start from a clean tree (`git status --short` prints nothing). The task's Acceptance Criteria are the definition of done.
2. Iterate with `make local-quick DOMAIN=<domain> PRESET=<preset>` (`clang-22-libcxx-debug` on Linux, `msvc-debug` on Windows); add `CTEST_ARGS='-R "<regex>"'` for one case.
3. Before committing, run `make local-gate PRESET=<preset>`. The gate always covers the whole repository: Ninja rebuilds, relinks and re-lints exactly what the diff reaches, and `lines-check` fails it when a C++ file under `app/` or `lib/` is over 500 lines (headers included), `rules-check` when `docs/DOMAIN_RULES.md` is stale or cites a test case that no longer exists, `debt-check` when `docs/DEBT.md` is not what the `ponytail:` markers generate, `docs-check` when a docs page is unindexed, a `local-*`/`prod-*`/`ci-*` target is named in no page, or a relative link or its `#anchor` does not resolve. Never narrow it by hand, never replace it with `make local-quick`, never skip it for a docs-only change (an unchanged tree passes in about 20 s). On Windows the gate cannot lint (see § Commands): run `make local-gate PRESET=clang-22-libcxx-debug` on Linux before pushing, so the change is linted before CI does it.
4. Run the extra checks the diff calls for, in addition to the gate:

   | The diff… | Also run |
   |---|---|
   | touches threads, mutexes, coroutines, shutdown or lifetime order, or the task names a sanitizer | `make asan && make tsan` (Linux only) |
   | touches `CMakeLists.txt`, `cmake/`, `CMakePresets.json`, `conan/`, `Makefile`, `mk/` or compiler-specific code | `make test PRESET=gcc-15-debug`, and on Windows `make test PRESET=msvc-debug` on the other OS too |
   | touches `scripts/` | every target that calls the script changed (`make ci-lock-check`, `make smoke`, `make coverage`, `make deps`) and its unit tests under `scripts/tests/` (`make lint` runs them, so the gate covers them) |
   | touches a parser a fuzz target drives, anything under `tests/fuzz/`, or a header one of them includes | `make fuzz` (Linux only; [Fuzzing § Before a commit](docs/FUZZING.md#before-a-commit)) |
   | the task names coverage | `make coverage` (Linux only) |

5. Fix a failure at its cause. Do not silence it (new `NOLINT`, relaxed `.clang-tidy`, deleted or loosened test, raised timeout) unless the task itself asks for that. If a criterion cannot be met, stop and report.
6. Commit once: the change, its tests, the doc updates and the deletion of the task file, with a Conventional Commit message.
7. Before any push: `make test PRESET=gcc-15-debug && make asan && make tsan` on Linux, and `make test` on Windows when the diff touches compiler-specific code or the build.

`make tsan` failing with `failed to set personality` or `unable to disable ASLR` means the container blocks TSan: stop and report, it is not a pass. A gate that runs longer than five minutes is a defect, not something to wait out: check for the `ld.lld not found` CMake warning and for `.ddi` steps in the build output.

## Non-negotiable rules

Each line is the whole rule in short; the link is the full text. The rule catalog is binding the same way — see [§ Domain rules](#domain-rules).

- **Layers.** A module links only the layers its own layer allows (table above), plus `aw::aw_tobus` and the infrastructure libraries; `core` links no domain and no bus. [§ Domain Boundaries](docs/ARCHITECTURE.md#domain-boundaries)
- **Bus, not calls.** Domains talk through `aw::tobus::IEventBus` only, taken as `std::shared_ptr`; only `app/src/runtime.cpp` names `InProcessBus`. The bus carries an **event** (`…Event`, a fact) or a **command** (`…Command`, one executor), never a query — a query is a coroutine method on an injected `core` interface. A new interaction is a struct in `core/events/<kind>.hpp` with `trace_id` first (`static_assert(events::HasTraceFirst<T>)`). A Brain feature is a `Handler<T>` (`brain/handler.hpp`): one class, one `handle(T message, CancellationToken)` coroutine (or a `handle_batch` that answers a whole burst), added by `create_orchestrator`; never subscribe, `co_spawn` or check cancellation inside a handler — `HandlerRunner` does that once, orders the one lane (the husband's batch first) and bounds the queue. [§ Domain Boundaries](docs/ARCHITECTURE.md#domain-boundaries)
- **Constructor injection.** A domain class never builds a collaborator and reads no ambient state (no `now()`, static RNG, `getenv`, process singleton; `telemetry/logger.hpp` is the one sanctioned global). Only `app/` and a domain's own production factory (`create_channel`, `create_orchestrator`) pick concrete types. A seam only the owning domain swaps lives in its `src/`, never in `core`. [§ Constructor Injection](docs/ARCHITECTURE.md#constructor-injection-and-the-composition-root)
- **Logging.** `Trace/Debug/Info/Warn/Error/Critical` from `telemetry/logger.hpp` — never `std::cout`, `printf`, `fmt::print` for diagnostics or `spdlog::` directly. Log aggressively; a log call never throws. **Never log a secret at any level**: QR login links, login codes, 2FA passwords, `api_hash`, `phone`, `tdlib_db_key`, proxy secret and credentials. [CODING_CONVENTIONS § Logging](docs/CODING_CONVENTIONS.md#logging)
- **Formatting and errors.** Strings are built with `fmt::format` (one `fmt::formatter<T>` per type, never `std::formatter`, `std::format`, `std::to_string` or `std::ostringstream`); a function that can fail returns `std::expected<T, core::Error>` with a stable `core::ErrorCode`, logged before it is returned. [CODING_CONVENTIONS](docs/CODING_CONVENTIONS.md#string-formatting)
- **Secrets in memory.** A secret held in RAM is a `platform::SecretString`; a plain `std::string` that must hold one is wiped with `platform::wipe_string` at its owner, and no copy outlives the handover. Neither the container nor a secret-wrapping type has a formatter, so formatting one is a compile error. [§ Secrets in memory](docs/CODING_CONVENTIONS.md#secrets-in-memory)
- **Types and trace ids.** Ids carry the `core::` aliases (`UserId`, `ChatId`, `MessageId`, `TraceId`) at every boundary — they are aliases, so argument order is on the reader. A trace id comes from `core/trace_id.hpp` (`make_random_trace_id_fn()` in production, `SequentialTraceIdSource` in tests), never from a hand-built string. [CODING_CONVENTIONS § Types](docs/CODING_CONVENTIONS.md#types-and-trace-ids)
- **Metrics.** Domains report through injected `core::ITelemetry`, never prometheus types; label values are enums, never ids or free text. [CODING_CONVENTIONS § Metrics](docs/CODING_CONVENTIONS.md#metrics-and-health)
- **Processes.** Never `std::system` or `popen`: an argument vector through `platform::run_command`, the launcher injected so tests spawn nothing. [CODING_CONVENTIONS § Processes](docs/CODING_CONVENTIONS.md#processes)
- **OS-specific code.** Every line that needs a POSIX or Win32 header lives in `lib/shared/platform` as a trio (`include/platform/<name>.hpp` + `src/posix/` + `src/win32/`), never an `#ifdef _WIN32` anywhere else — tests included (`tests/posix_test.cpp` under `if(BUILD_TESTING AND NOT WIN32)`, never `#ifndef _WIN32` in a test). `platform` links nothing and never logs. A Windows half never exercised on the real OS is a fail-closed stub with a `ponytail:` note. [ARCHITECTURE § Build and Test](docs/ARCHITECTURE.md#build-and-test)
- **TDLib.** `ClientManager::receive()` runs on one dedicated `std::thread`, never a coroutine or pool thread; stop the loop before destroying the client, after the explicit `close`. `TgChannel` talks to the `ITdClient` seam only; `src/td/td_client.cpp` is the one TU including `td/telegram/Client.h`, and `Td::TdStatic` is in `channel_tg`'s `PRIVATE_DEPS` (`app/tests/tdlib_leak_probe.cpp` guards it). The message filter infers nothing from an id: chat and sender kinds come from `updateNewChat` / `updateUser`. The console is never read from the receive thread (`request_prompt()` → prompt thread → injected `auth_input_fn`). [ARCHITECTURE § Domain Boundaries](docs/ARCHITECTURE.md#domain-boundaries), [§ Domain Boundaries semantics](docs/ARCHITECTURE.md#domain-boundaries)
- **`channel_tg`'s `src/` is a ladder.** Its files live in `td`, `inbound`, `auth`, `outbound`, `limits`, `requests`, `queries` and `channel`, and that list is the dependency order: a file includes its own directory or an earlier one only, and `cmake/aw_smlq_sfw__check_src_ladder.cmake` fails the build on an upward include or a file directly under `src/`. A phase's new area is a new directory before `channel/`. `brain`'s `src/` is a ladder on the same check, in its own order (`character`, `prompt`, `tools`, `turn`, `handlers`, `orchestrator`), and a phase's new area goes before `handlers`. [§ Domain Boundaries](docs/ARCHITECTURE.md#domain-boundaries)
- **Configuration.** Settings live in the tracked `app/config.base.json` plus one untracked per-mode override under `app/` that names it with `extends`; the run targets pass their mode's file as `--config`. No `.env`, no env-var settings, the only env input being `SMLQ_CONFIG_PATH`. An unknown key is a `config_invalid` error by dot path. A setting arrives with the feature that reads it, never before. [CONFIGURATION § Adding a setting](docs/CONFIGURATION.md#adding-a-setting)
- **Dependencies.** Third-party libraries are Conan requirements in `conan/conanfile.py`; after adding one, `make local-lock PRESET=gcc-15-debug` and commit `conan/conan.lock` (`make ci-lock-check` in CI never updates). `DEPS` are public, `PRIVATE_DEPS` implementation-only. First-party recipes stay out of the lock on purpose — do not "fix" that. [DEVELOPMENT § Conan and lockfiles](docs/DEVELOPMENT.md#conan-and-lockfiles)
- **Compose and CI.** `docker/compose.yml` is the whole graph, driven through the five run targets — `make local`, `local-docker`, `local-mock`, `local-docker-mock`, `prod`, with `COMPOSE_LLM_BRAIN`, `COMPOSE_LLM_EMBED` and `COMPOSE_LLM_OBS` — and `scripts/compose.py` (which adds `--project-directory`, the `-f` files and the profiles); a service no code calls yet sits behind a profile, and `depends_on` is declared only by the feature that calls the service, in `docker/profiles/`. Every image is pinned by tag or digest — `make ci-docker-check` renders every override combination and fails a file that breaks either rule; third-party actions by commit SHA. [DOCKER](docs/DOCKER.md), [ARCHITECTURE § Build and Test](docs/ARCHITECTURE.md#build-and-test)
- **Generated artifacts.** `CHANGELOG.md` is owned by the release workflow; never edit it or add entries in a feature, fix, refactor, test or docs commit. `smlq_sfw::build_info` is the one source of the version — never type a version string a second time. [CODING_CONVENTIONS § Commit messages](docs/CODING_CONVENTIONS.md#commit-messages)

## Domain rules

[docs/DOMAIN_RULES.md](docs/DOMAIN_RULES.md) catalogs the business rules — who may talk to the bot, what is filtered, rate-limited or refused — each by a stable `RULE-*` ID, and is **binding for business behaviour**:

- **A cataloged rule changes only in a task that names its `RULE-*` ID**, with the catalog entry and its tagged test updated in the same commit. A new rule arrives the same way — never as code first and a catalog line later.
- **Every implemented entry is pinned by a Catch2 case tagged with the same ID** (`[RULE-CHAT-03]`, uppercase with hyphens); a `planned` rule has no code and no test until its phase lands. `make rules-check` (in the gate) fails on an implemented rule without a pin, a pin naming a case that no longer exists, or a catalog that no longer matches its rows.

## Comments

The full text of each rule: [CODING_CONVENTIONS § Comments](docs/CODING_CONVENTIONS.md#comments). **English only** · **Explain "Why", not "What"** · **Prefer block comments** · **No commented-out code** · **A `NOLINT` names an enabled check and states its reason** · **A `ponytail:` names the ceiling and the upgrade path** · **Doxygen headers** · **A `@file` block in every `.hpp` and `.cpp` under `app/` and `lib/`**.

## Testing

The full text of each rule: [CODING_CONVENTIONS § Testing](docs/CODING_CONVENTIONS.md#testing). **Always test locally** · **A number in prose is a pinned number** · **`.clang-tidy` enables every check and subtracts** · **No test hooks in production classes** · **Every test case asserts something production code did** · **One file, one responsibility, at most 500 lines** — `make lines-check` fails the gate on any C++ file over it, headers included.

- **Keep this file a router:** when introducing a new rule, pattern, or library, write the rule into the `docs/` page that owns the topic and add here one line that points at it, in the same commit. Keep the `## Testing` and `## Comments` headings — other documents link to them.
