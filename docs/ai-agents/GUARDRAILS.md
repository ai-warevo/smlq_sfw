# Guardrails

The rules that are always in force, in one line each; the link is the full text. The rule catalog is binding the
same way — see [DOMAIN_RULE_CHANGE](../skills/DOMAIN_RULE_CHANGE.md) and [DOMAIN_RULES](../DOMAIN_RULES.md).

## Non-negotiable rules

- **Layers.** A module links only the layers its own layer allows (the table in
  [REPO_CONTEXT § Layers](REPO_CONTEXT.md#layers)), plus `aw::aw_tobus` and the infrastructure libraries; `core`
  links no domain and no bus. [§ Domain Boundaries](../DOMAIN_BOUNDARIES.md)
- **Bus, not calls.** Domains talk through `aw::tobus::IEventBus` only, taken as `std::shared_ptr`; only
  `app/src/runtime.cpp` names `InProcessBus`. The bus carries an **event** (`…Event`, a fact) or a **command**
  (`…Command`, one executor), never a query — a query is a coroutine method on an injected `core` interface. A new
  interaction is a struct in `core/events/<kind>.hpp` with `trace_id` first (`static_assert(events::HasTraceFirst<T>)`).
  A Brain feature is a `Handler<T>` (`brain/handler.hpp`): one class, one `handle(T message, CancellationToken)`
  coroutine (or a `handle_batch` that answers a whole burst), added by `create_orchestrator`; never subscribe,
  `co_spawn` or check cancellation inside a handler — `HandlerRunner` does that once, orders the one lane (the
  husband's batch first) and bounds the queue. [§ Domain Boundaries](../DOMAIN_BOUNDARIES.md)
- **Constructor injection.** A domain class never builds a collaborator and reads no ambient state (no `now()`,
  static RNG, `getenv`, process singleton; `telemetry/logger.hpp` is the one sanctioned global). Only `app/` and a
  domain's own production factory (`create_channel`, `create_orchestrator`) pick concrete types. A seam only the
  owning domain swaps lives in its `src/`, never in `core`.
  [§ Constructor Injection](../COMPOSITION.md#constructor-injection-and-the-composition-root)
- **Logging.** `Trace/Debug/Info/Warn/Error/Critical` from `telemetry/logger.hpp` — never `std::cout`, `printf`,
  `fmt::print` for diagnostics or `spdlog::` directly. Log aggressively; a log call never throws. **Never log a
  secret at any level**: QR login links, login codes, 2FA passwords, `api_hash`, `phone`, `tdlib_db_key`, proxy
  secret and credentials. [CODING_CONVENTIONS § Logging](../CODING_CONVENTIONS.md#logging)
- **Formatting and errors.** Strings are built with `fmt::format` (one `fmt::formatter<T>` per type, never
  `std::formatter`, `std::format`, `std::to_string` or `std::ostringstream`); a function that can fail returns
  `std::expected<T, core::Error>` with a stable `core::ErrorCode`, logged before it is returned.
  [CODING_CONVENTIONS](../CODING_CONVENTIONS.md#string-formatting)
- **Secrets in memory.** A secret held in RAM is a `platform::SecretString`; a plain `std::string` that must hold
  one is wiped with `platform::wipe_string` at its owner, and no copy outlives the handover. Neither the container
  nor a secret-wrapping type has a formatter, so formatting one is a compile error.
  [§ Secrets in memory](../CODING_CONVENTIONS.md#secrets-in-memory)
- **Types and trace ids.** Ids carry the `core::` aliases (`UserId`, `ChatId`, `MessageId`, `TraceId`) at every
  boundary — they are aliases, so argument order is on the reader. A trace id comes from `core/trace_id.hpp`
  (`make_random_trace_id_fn()` in production, `SequentialTraceIdSource` in tests), never from a hand-built string.
  [CODING_CONVENTIONS § Types](../CODING_CONVENTIONS.md#types-and-trace-ids)
- **Metrics.** Domains report through injected `core::ITelemetry`, never prometheus types; label values are enums,
  never ids or free text. [CODING_CONVENTIONS § Metrics](../CODING_CONVENTIONS.md#metrics-and-health)
- **Processes.** Never `std::system` or `popen`: an argument vector through `platform::run_command`, the launcher
  injected so tests spawn nothing. [CODING_CONVENTIONS § Processes](../CODING_CONVENTIONS.md#processes)
- **OS-specific code.** Every line that needs a POSIX or Win32 header lives in `lib/shared/platform` as a trio
  (`include/platform/<name>.hpp` + `src/posix/` + `src/win32/`), never an `#ifdef _WIN32` anywhere else — tests
  included (`tests/posix_test.cpp` under `if(BUILD_TESTING AND NOT WIN32)`, never `#ifndef _WIN32` in a test).
  `platform` links nothing and never logs. A Windows half never exercised on the real OS is a fail-closed stub
  with a `ponytail:` note. [DEPENDENCIES § What is pinned](../DEPENDENCIES.md#what-is-pinned-and-what-floats)
- **TDLib.** `ClientManager::receive()` runs on one dedicated `std::thread`, never a coroutine or pool thread; stop
  the loop before destroying the client, after the explicit `close`. `TgChannel` talks to the `ITdClient` seam
  only; `src/td/td_client.cpp` is the one TU including `td/telegram/Client.h`, and `Td::TdStatic` is in
  `channel_tg`'s `PRIVATE_DEPS` (`app/tests/tdlib_leak_probe.cpp` guards it). The message filter infers nothing
  from an id: chat and sender kinds come from `updateNewChat` / `updateUser`. The console is never read from the
  receive thread (`request_prompt()` → prompt thread → injected `auth_input_fn`).
  [§ Domain Boundaries](../DOMAIN_BOUNDARIES.md)
- **`channel_tg`'s `src/` is a ladder.** Its files live in `td`, `inbound`, `auth`, `outbound`, `limits`,
  `requests`, `queries` and `channel`, and that list is the dependency order: a file includes its own directory or
  an earlier one only, and `cmake/aw_smlq_sfw__check_src_ladder.cmake` fails the build on an upward include or a
  file directly under `src/`. A phase's new area is a new directory before `channel/`. `brain`'s `src/` is a
  ladder on the same check, in its own order (`character`, `prompt`, `tools`, `turn`, `handlers`, `orchestrator`),
  and a phase's new area goes before `handlers`. [§ Domain Boundaries](../DOMAIN_BOUNDARIES.md)
- **Configuration.** Settings live in the tracked `app/config.base.json` plus one untracked per-mode override
  under `app/` that names it with `extends`; the run targets pass their mode's file as `--config`. No `.env`, no
  env-var settings, the only env input being `SMLQ_CONFIG_PATH`. An unknown key is a `config_invalid` error by dot
  path. A setting arrives with the feature that reads it, never before.
  [CONFIGURATION § Adding a setting](../CONFIGURATION.md#adding-a-setting)
- **Dependencies.** Third-party libraries are Conan requirements in `conan/conanfile.py`; after adding one,
  `make local-lock PRESET=gcc-15-debug` and commit `conan/conan.lock` (`make ci-lock-check` in CI never updates).
  `DEPS` are public, `PRIVATE_DEPS` implementation-only. First-party recipes stay out of the lock on purpose — do
  not "fix" that. [DEVELOPMENT § Conan and lockfiles](../DEVELOPMENT.md#conan-and-lockfiles)
- **Compose and CI.** `docker/compose.yml` is the whole graph, driven through the five run targets — `make local`,
  `local-docker`, `local-mock`, `local-docker-mock`, `prod`, with `COMPOSE_LLM_BRAIN`, `COMPOSE_LLM_EMBED` and
  `COMPOSE_LLM_OBS` — and `scripts/compose.py` (which adds `--project-directory`, the `-f` files and the
  profiles); a service no code calls yet sits behind a profile, and `depends_on` is declared only by the feature
  that calls the service, in `docker/profiles/`. Every image is pinned by tag or digest — `make ci-docker-check`
  renders every override combination and fails a file that breaks either rule; third-party actions by commit SHA.
  [DOCKER](../DOCKER.md), [DEPENDENCIES § What is pinned](../DEPENDENCIES.md#what-is-pinned-and-what-floats)
- **Generated artifacts.** `CHANGELOG.md` is owned by the release workflow; never edit it or add entries in a
  feature, fix, refactor, test or docs commit. `smlq_sfw::build_info` is the one source of the version — never
  type a version string a second time. [CODING_CONVENTIONS § Commit messages](../CODING_CONVENTIONS.md#commit-messages)

## Repository access boundaries

- `../tpl` (`aw::tpl`) and `../tobus` (`aw::tobus`) are editable sibling repositories. The agent may read and modify their source files when the task requires it.
- Commits and pushes to `../tpl` or `../tobus` require explicit user approval immediately before the operation.
- `../.github` (`ai-warevo/.github`) holds the reusable workflows this repository's CI calls (`reusable__common__build_cpp23.yml`, `reusable__common__sanitizers_cpp23.yml`, …). The agent may read it freely and modify it when a CI change needs a new reusable input or step; prefer what the existing inputs already do (`test_cmd: make test && make smoke` needs no change). It is shared by every ai-warevo repository: a new input keeps a backward-compatible default, and it must be on its `main` before a workflow here references it.
- Commits and pushes to `../.github` require explicit user approval immediately before the operation.
- `../td` is a foreign repository. The agent may read its source while working on Telegram TD/TDLib integration, but must never edit, commit, or push changes there.

## Comments

The full text of each rule: [CODING_CONVENTIONS § Comments](../CODING_CONVENTIONS.md#comments). **English only** ·
**Explain "Why", not "What"** · **Prefer block comments** · **No commented-out code** · **A `NOLINT` names an
enabled check and states its reason** · **A `ponytail:` names the ceiling and the upgrade path** · **Doxygen
headers** · **A `@file` block in every `.hpp` and `.cpp` under `app/` and `lib/`**.

## Documentation direction

The dependency between the two documentation trees is **one-way**: a human page (`README.md`, `SECURITY.md`, a
top-level `docs/*.md`, or a scenario page under `docs/e2e/`) never links to or names an agent document (`AGENTS.md`,
`docs/skills/`, `docs/ai-agents/`), and never addresses an agent; the agent documents may link to every human page.
A change to a human page keeps it that way. `make docs-check` fails a human page that names or points into the agent
tree, fails an agent page that `AGENTS.md` does not link, fails `AGENTS.md` over its 130-line router ceiling, and
fails a scenario page that `docs/E2E_SCENARIOS.md` does not link, that is over its 200-line ceiling, or whose case
breaks the grammar that page defines.
