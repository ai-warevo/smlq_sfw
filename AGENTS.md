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
| adds or changes a `config.json` key | [docs/CONFIGURATION.md](docs/CONFIGURATION.md) § Adding a setting |
| touches logging, metrics, `/health`, `/metrics`, CLI flags, exit codes | [docs/CODING_CONVENTIONS.md](docs/CODING_CONVENTIONS.md) § Logging / Metrics, [docs/ARCHITECTURE.md § Observability](docs/ARCHITECTURE.md#observability), [docs/RUNTIME.md](docs/RUNTIME.md) |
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
                  health), llm (the llama.cpp HTTP adapter). A module arrives with the phase that first calls it,
                  never ahead of it as a stub
lib/domains/      event-bus participants, isolated from one another: channel_tg (TDLib ↔ IChannel), brain
                  (business logic orchestrator)
docs/             architecture, conventions, rules — what is built and binding; ROADMAP.md indexes the phase plans
todo/             what is next: backlog tasks `NNN-*.md` (one commit each) and phase plans `mvp_<phase>.md`
scripts/          Python 3 standard-library helpers for the Makefile's multi-step targets (deps, lint, lock, coverage, smoke,
                  compose, rules — the generator and checker behind docs/DOMAIN_RULES.md)
mk/               the Makefile's modules, one per zone: build.mk, quality.mk, local.mk (the developer loop and the
                  local Compose targets), prod.mk, ci.mk — the root Makefile keeps the shared variables and help
                  and includes them (DEVELOPMENT § Build loop)
docker/           the Compose graph: compose.yml (the base), the scenario overlays (local, local-wiremock, prod),
                  profiles/ (the depends_on fragments), the dev and CI Dockerfiles (DOCKER § Compose services)
tools/            outside the build: the agent and ComfyUI specs, and wiremock/ (mappings + __files for the http-mock
                  test double, LOCAL § Test double for HTTP services)
```

The folder under `lib/` **is** the layer, and the layer **is** the dependency rule:

| Layer | Module | May link (`smlq_sfw::`) |
|---|---|---|
| `core` | `core` | nothing |
| `shared` | `platform`, `qr` | nothing |
| `infra` | `telemetry` | `core`, `shared`, `infra` |
| `domains` | `channel_tg`, `brain` | `core`, `shared`, `infra` — **never another `domains/` module** |

Where new code goes: a contract another module implements → `core/`; a dependency-free capability → `shared/`; an implementation of a `core` interface → `infra/`; anything that publishes or subscribes on `IEventBus` → `domains/`. `aw_smlq_sfw__check_domain_graph()` (root `CMakeLists.txt`) fails the configure on any edge outside this table, so the rule is enforced, not remembered. The full tree is in [docs/ARCHITECTURE.md § Directory Structure](docs/ARCHITECTURE.md#directory-structure).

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
make local-gate  PRESET=clang-22-libcxx-debug                # commit gate: format, build, all tests, lint, rules-check
make format | build | test | lint                      # the gate's steps, one by one
make local-run PRESET=<preset>                               # deps → build → install to dist/<preset>/ → start that binary
make smoke                                             # start the installed binary with --version (no credentials)
make asan && make tsan                                 # sanitizer trees (gcc-15; Linux only)
```

Lint runs on the Linux clang-22 toolchain only; on Windows `LINT_SKIP=1` (`make local-gate PRESET=msvc-debug LINT_SKIP=1`) is the explicit opt-out, and the change is linted for the first time in CI — format it first or run the gate on Linux before pushing. `make asan`, `make tsan` and `make coverage` are `gcc-15-*` presets and do not exist on Windows. The toolchain matrix and what each preset covers: [docs/DEVELOPMENT.md § Toolchains](docs/DEVELOPMENT.md#toolchains).

## Task loop

Backlog tasks are `todo/NNN-*.md`. One task = one commit; never batch tasks and never commit half a task.

1. Start from a clean tree (`git status --short` prints nothing). The task's Acceptance Criteria are the definition of done.
2. Iterate with `make local-quick DOMAIN=<domain> PRESET=<preset>` (`clang-22-libcxx-debug` on Linux, `msvc-debug` on Windows); add `CTEST_ARGS='-R "<regex>"'` for one case.
3. Before committing, run `make local-gate PRESET=<preset>`. The gate always covers the whole repository: Ninja rebuilds, relinks and re-lints exactly what the diff reaches, and `rules-check` fails it when `docs/DOMAIN_RULES.md` is stale or cites a test case that no longer exists. Never narrow it by hand, never replace it with `make local-quick`, never skip it for a docs-only change (an unchanged tree passes in about 20 s). On Windows the gate cannot lint (see § Commands): run `make local-gate PRESET=clang-22-libcxx-debug` on Linux before pushing, so the change is linted before CI does it.
4. Run the extra checks the diff calls for, in addition to the gate:

   | The diff… | Also run |
   |---|---|
   | touches threads, mutexes, coroutines, shutdown or lifetime order, or the task names a sanitizer | `make asan && make tsan` (Linux only) |
   | touches `CMakeLists.txt`, `cmake/`, `CMakePresets.json`, `conan/`, `Makefile`, `mk/` or compiler-specific code | `make test PRESET=gcc-15-debug`, and on Windows `make test PRESET=msvc-debug` on the other OS too |
   | touches `scripts/` | every target that calls the script changed (`make ci-lock-check`, `make smoke`, `make coverage`, `make deps`) and its unit tests under `scripts/tests/` (`make lint` runs them, so the gate covers them); the gate lints nothing else under `scripts/`, so a broken script can sit under a green gate |
   | the task names coverage | `make coverage` (Linux only) |

5. Fix a failure at its cause. Do not silence it (new `NOLINT`, relaxed `.clang-tidy`, deleted or loosened test, raised timeout) unless the task itself asks for that. If a criterion cannot be met, stop and report.
6. Commit once: the change, its tests, the doc updates and the deletion of the task file, with a Conventional Commit message.
7. Before any push: `make test PRESET=gcc-15-debug && make asan && make tsan` on Linux, and `make test` on Windows when the diff touches compiler-specific code or the build.

`make tsan` failing with `failed to set personality` or `unable to disable ASLR` means the container blocks TSan: stop and report, it is not a pass. A gate that runs longer than five minutes is a defect, not something to wait out: check for the `ld.lld not found` CMake warning and for `.ddi` steps in the build output.

## Non-negotiable rules

Each line is the whole rule in short; the link is the full text. The rule catalog is binding the same way — see [§ Domain rules](#domain-rules).

- **Layers.** A module links only the layers its own layer allows (table above), plus `aw::aw_tobus` and the infrastructure libraries; `core` links no domain and no bus. [§ Domain Boundaries](docs/ARCHITECTURE.md#domain-boundaries)
- **Bus, not calls.** Domains talk through `aw::tobus::IEventBus` only, taken as `std::shared_ptr`; only `app/src/runtime.cpp` names `InProcessBus`. The bus carries an **event** (`…Event`, a fact) or a **command** (`…Command`, one executor), never a query — a query is a coroutine method on an injected `core` interface. A new interaction is a struct in `core/events/<kind>.hpp` with `trace_id` first (`static_assert(events::HasTraceFirst<T>)`). A Brain feature is a `Handler<T>` (`brain/handler.hpp`): one class, one `handle(T message, CancellationToken)` coroutine, added by `create_orchestrator`; never subscribe, `co_spawn` or check cancellation inside a handler — `HandlerRunner` does that once, orders per chat and bounds the queue. [§ Domain Boundaries](docs/ARCHITECTURE.md#domain-boundaries)
- **Constructor injection.** A domain class never builds a collaborator and reads no ambient state (no `now()`, static RNG, `getenv`, process singleton; `telemetry/logger.hpp` is the one sanctioned global). Only `app/` and a domain's own production factory (`create_channel`, `create_orchestrator`) pick concrete types. A seam only the owning domain swaps lives in its `src/`, never in `core`. [§ Constructor Injection](docs/ARCHITECTURE.md#constructor-injection-and-the-composition-root)
- **Logging.** `Trace/Debug/Info/Warn/Error/Critical` from `telemetry/logger.hpp` — never `std::cout`, `printf`, `fmt::print` for diagnostics or `spdlog::` directly. Log aggressively; a log call never throws. **Never log a secret at any level**: QR login links, login codes, 2FA passwords, `api_hash`, `phone`, `tdlib_db_key`, proxy secret and credentials. [CODING_CONVENTIONS § Logging](docs/CODING_CONVENTIONS.md#logging)
- **Formatting and errors.** Strings are built with `fmt::format` (one `fmt::formatter<T>` per type, never `std::formatter`, `std::format`, `std::to_string` or `std::ostringstream`); a function that can fail returns `std::expected<T, core::Error>` with a stable `core::ErrorCode`, logged before it is returned. [CODING_CONVENTIONS](docs/CODING_CONVENTIONS.md#string-formatting)
- **Types and trace ids.** Ids carry the `core::` aliases (`UserId`, `ChatId`, `MessageId`, `TraceId`) at every boundary — they are aliases, so argument order is on the reader. A trace id comes from `core/trace_id.hpp` (`make_random_trace_id_fn()` in production, `SequentialTraceIdSource` in tests), never from a hand-built string. [CODING_CONVENTIONS § Types](docs/CODING_CONVENTIONS.md#types-and-trace-ids)
- **Metrics.** Domains report through injected `core::ITelemetry`, never prometheus types; label values are enums, never ids or free text. [CODING_CONVENTIONS § Metrics](docs/CODING_CONVENTIONS.md#metrics-and-health)
- **Processes.** Never `std::system` or `popen`: an argument vector through `platform::run_command`, the launcher injected so tests spawn nothing. [CODING_CONVENTIONS § Processes](docs/CODING_CONVENTIONS.md#processes)
- **OS-specific code.** Every line that needs a POSIX or Win32 header lives in `lib/shared/platform` as a trio (`include/platform/<name>.hpp` + `src/posix/` + `src/win32/`), never an `#ifdef _WIN32` anywhere else — tests included (`tests/posix_test.cpp` under `if(BUILD_TESTING AND NOT WIN32)`, never `#ifndef _WIN32` in a test). `platform` links nothing and never logs. A Windows half never exercised on the real OS is a fail-closed stub with a `ponytail:` note. [ARCHITECTURE § Build and Test](docs/ARCHITECTURE.md#build-and-test)
- **TDLib.** `ClientManager::receive()` runs on one dedicated `std::thread`, never a coroutine or pool thread; stop the loop before destroying the client, after the explicit `close`. `TgChannel` talks to the `ITdClient` seam only; `src/td_client.cpp` is the one TU including `td/telegram/Client.h`, and `Td::TdStatic` is in `channel_tg`'s `PRIVATE_DEPS` (`app/tests/tdlib_leak_probe.cpp` guards it). The message filter infers nothing from an id: chat and sender kinds come from `updateNewChat` / `updateUser`. The console is never read from the receive thread (`request_prompt()` → prompt thread → injected `auth_input_fn`). [ARCHITECTURE § Domain Boundaries](docs/ARCHITECTURE.md#domain-boundaries), [§ Domain Boundaries semantics](docs/ARCHITECTURE.md#domain-boundaries)
- **Configuration.** All settings live in `config.json`; no `.env`, no env-var settings, the only env input being `SMLQ_CONFIG_PATH`. An unknown key is a `config_invalid` error by dot path. A setting arrives with the feature that reads it, never before. [CONFIGURATION § Adding a setting](docs/CONFIGURATION.md#adding-a-setting)
- **Dependencies.** Third-party libraries are Conan requirements in `conan/conanfile.py`; after adding one, `make local-lock PRESET=gcc-15-debug` and commit `conan/conan.lock` (`make ci-lock-check` in CI never updates). `DEPS` are public, `PRIVATE_DEPS` implementation-only. First-party recipes stay out of the lock on purpose — do not "fix" that. [DEVELOPMENT § Conan and lockfiles](docs/DEVELOPMENT.md#conan-and-lockfiles)
- **Compose and CI.** `docker/compose.yml` is the whole graph, driven through `make local-docker-up COMPOSE_LLM=<cpu|gpu|integration>` (`scripts/compose.py` adds `--project-directory` and the `-f` files); a service no code calls yet sits behind a profile, and `depends_on` is declared only by the feature that calls the service. Every image is pinned by tag or digest — `make ci-docker-check` renders every override combination and fails a file that breaks either rule; third-party actions by commit SHA. [DOCKER](docs/DOCKER.md), [ARCHITECTURE § Build and Test](docs/ARCHITECTURE.md#build-and-test)
- **Generated artifacts.** `CHANGELOG.md` is owned by the release workflow; never edit it or add entries in a feature, fix, refactor, test or docs commit. `smlq_sfw::build_info` is the one source of the version — never type a version string a second time. [CODING_CONVENTIONS § Commit messages](docs/CODING_CONVENTIONS.md#commit-messages)

## Domain rules

[docs/DOMAIN_RULES.md](docs/DOMAIN_RULES.md) catalogs the business rules — who may talk to the bot, what is filtered, rate-limited or refused — each by a stable `RULE-*` ID, and is **binding for business behaviour**:

- **A cataloged rule changes only in a task that names its `RULE-*` ID**, with the catalog entry and its tagged test updated in the same commit. A new rule arrives the same way — never as code first and a catalog line later.
- **Every implemented entry is pinned by a Catch2 case tagged with the same ID** (`[RULE-CHAT-03]`, uppercase with hyphens); a `planned` rule has no code and no test until its phase lands. `make rules-check` (in the gate) fails on an implemented rule without a pin, a pin naming a case that no longer exists, or a catalog that no longer matches its rows.

## Comments

- **English only:** All comments, commit messages, and documentation must be in English.
- **Explain "Why", not "What":** Delete comments that narrate code (e.g., `// increment i`, `// null check`); keep only those explaining intent, business logic, non-obvious edge cases, or architectural constraints.
- **Prefer block comments:** Use `/* ... */` for multi-line or standalone comments; use `//` only for rare, ultra-short inline notes or tool directives (`// NOLINT`, `// clang-format off`).
- **No commented-out code:** a commented-out declaration is a contract the compiler does not check, and one that drifts from the design documents unnoticed. Planned API is described in the phase plans under `todo/` (each plan's Target Modules & Interfaces) and lands as compiling code with its first caller.
- **A `NOLINT` names an enabled check and states its reason:** clang-tidy ignores the text after `NOLINT(check)`, so `// NOLINTNEXTLINE(check) — why` keeps the marker one line (within 120 columns; a longer reason goes in a block comment above, `NOLINTBEGIN`/`NOLINTEND` fences a region). A marker for a check `.clang-tidy` disables is deleted, not kept as documentation: it suppresses nothing.
- **Doxygen headers:** Use `/** ... */` only for public API, classes, or functions that need external documentation.

## Testing

- **Always test locally** before claiming it works: `make local-gate PRESET=<preset>` must end with `GATE PASSED` on the host's toolchain (`clang-22-libcxx-debug` on Linux, `msvc-debug` on Windows). CI is a gate, not a debugger.
- **`.clang-tidy` enables every check and subtracts:** each `-check` line names what the check would flag in this repository and why that is not a defect; a check with nothing to flag is left on. A new exclusion is a reviewed line in that file with its evidence, never a default, and a finding in the code is fixed at its cause or carries a reasoned `NOLINT` (§ Comments). `HeaderFilterRegex` is anchored on `app/` and `lib/<layer>/`, never on the checkout's directory name, and a public header is analysed only through a translation unit that includes it.
- **No test hooks in production classes:** `TgChannel` is declared once in the private `src/tg_channel_impl.hpp`, is named nowhere outside `src/`, and has no test interface. Tests build it with `make_channel` ([src/tg_channel_factory.hpp](lib/domains/channel_tg/src/tg_channel_factory.hpp)), where every environment dependency (QR renderer, console input, TDLib client, steady and wall clock, trace-id source) is a constructor injection, and drive the real `start()`, receive loop and `stop()` through `testing::FakeTdClient` in `tests/testing.hpp`: queue an update, then `FakeTdClient::wait_idle()` and `bus->drain()` before asserting on sent requests, bus events or the recording telemetry. Test support lives under a domain's `tests/`, never under `include/`. Never add a setter, flag or second interface to a production class to make a test easier — add an injection or assert through a surface that already exists.
- **Every test case asserts something production code did:** a state it reached, a request it emitted, a record it logged. A case that is `SUCCEED()` or `REQUIRE(true)` alone, a struct copied and compared with itself, or a helper the test file defines and then tests against literals is not a test — delete it or turn it into one. A test file never carries a copy of production logic (a predicate that *checks* output, a regex or a table, is an oracle and is fine), and a dependency's behaviour (`tobus`, TDLib) is tested by the dependency, not here. A module with no behaviour is not in the tree (§ Repository layout): every module has a test binary, so the test count in `ctest` counts tests.
- **One file, one responsibility, at most 500 lines:** every `.cpp` under `lib/` and `app/` — production and tests alike — stays at or below 500 physical lines (blank lines and comments count) and carries one cohesive responsibility; a file that would cross the ceiling is split along that responsibility, not compressed to fit. Headers have no ceiling. An exception is a backlog task that records its rationale.
- **Keep this file a router:** when introducing a new rule, pattern, or library, write the rule into the `docs/` page that owns the topic and add here one line that points at it, in the same commit. Keep the `## Testing` and `## Comments` headings — other documents link to them.
