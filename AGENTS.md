# AGENTS.md

smlq_sfw is a modular C++23 Telegram bot. Read [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) before changing `lib/`; every domain is owned by one library target, and direct cross-domain dependencies are prohibited.

## Repository layout

```
app/              executable: app.cpp = CLI bootstrap (run(argv)); runtime.cpp = the composition root
     (run_configured, host-agnostic: a TUI/GUI/library host calls it with its own StopSource)
lib/core/         contracts: interfaces, events, types, error codes, config. Links nothing smlq_sfw::.
lib/shared/       leaf utilities, link nothing smlq_sfw::: platform (OS primitives, one trio per feature,
                  include/platform/<name>.hpp + src/{posix,win32}/<name>.cpp), qr (QR Code encoder)
lib/infra/        implementations behind a core interface, never on the bus: telemetry (logging, metrics,
                  health). A module arrives with the phase that first calls it, never ahead of it as a stub
lib/domains/      event-bus participants, isolated from one another: channel_tg (TDLib ↔ IChannel), brain
                  (business logic orchestrator)
docs/             architecture, MVP phase docs
scripts/          Python 3 standard-library helpers for the Makefile's multi-step targets (deps, lint, lock, coverage, smoke,
                  rules — the generator and checker behind docs/DOMAIN_RULES.md)
```

The folder under `lib/` **is** the layer, and the layer **is** the dependency rule:

| Layer | Module | May link (`smlq_sfw::`) |
|---|---|---|
| `core` | `core` | nothing |
| `shared` | `platform`, `qr` | nothing |
| `infra` | `telemetry` | `core`, `shared`, `infra` |
| `domains` | `channel_tg`, `brain` | `core`, `shared`, `infra` — **never another `domains/` module** |

Where new code goes: a contract another module implements → `core/`; a dependency-free capability → `shared/`; an implementation of a `core` interface → `infra/`; anything that publishes or subscribes on `IEventBus` → `domains/`. `aw_smlq_sfw__check_domain_graph()` (root `CMakeLists.txt`) fails the configure on any edge outside this table, so the rule is enforced, not remembered.

## Repository access boundaries

- `../tpl` (`aw::tpl`) and `../tobus` (`aw::tobus`) are editable sibling repositories. The agent may read and modify their source files when the task requires it.
- Commits and pushes to `../tpl` or `../tobus` require explicit user approval immediately before the operation.
- `../.github` (`ai-warevo/.github`) holds the reusable workflows this repository's CI calls (`reusable__common__build_cpp23.yml`, `reusable__common__sanitizers_cpp23.yml`, …). The agent may read it freely and modify it when a CI change needs a new reusable input or step; prefer what the existing inputs already do (`test_cmd: make test && make smoke` needs no change). It is shared by every ai-warevo repository: a new input keeps a backward-compatible default, and it must be on its `main` before a workflow here references it.
- Commits and pushes to `../.github` require explicit user approval immediately before the operation.
- `../td` is a foreign repository. The agent may read its source while working on Telegram TD/TDLib integration, but must never edit, commit, or push changes there.

## Commands

Pass `PRESET=<preset>` explicitly on every command. The Makefile's default follows the host — `msvc-debug` on Windows, `clang-22-libcxx-debug` elsewhere — so a bare `make build` resolves to a preset that exists on the machine that runs it; the explicit form is still what the examples use, because a shell's history outlives the machine.

```sh
make quick DOMAIN=brain PRESET=clang-22-libcxx-debug   # inner loop: build and run one domain's tests
make gate  PRESET=clang-22-libcxx-debug                # commit gate: format, build, all tests, lint
make format | build | test | lint                      # the gate's steps, one by one
make run PRESET=<preset>                                 # deps → build → install to dist/<preset>/ → start that binary
make smoke                                             # start the installed binary with --version (no credentials)
make asan && make tsan                                 # sanitizer trees (gcc-15; Linux only)
```

### Toolchains

| Host | `PRESET` | Compiler | Build | Test | Lint |
|---|---|---|---|---|---|
| Linux | `clang-22-libcxx-debug` | clang 22, libc++ | ✓ | ✓ | ✓ (`make lint`, `clang-22-libcxx-lint`) |
| Linux | `gcc-15-debug` | GCC 15 | ✓ | ✓ | — |
| Linux | `gcc-15-asan` / `gcc-15-tsan` | GCC 15 + sanitizer | ✓ | ✓ | — |
| Windows | `msvc-debug` / `msvc-release` | MSVC 19.5 (`cl`), VS 18 generator | ✓ | ✓ | — (see below) |

Lint (`clang-format-22`, `clang-tidy-22`) runs on the Linux clang-22 toolchain only; CI's lint job is Linux-only and the Windows job runs build and test. A missing tool fails `make lint`; a skip that reads as success is how an unlinted change reaches CI. `LINT_SKIP=1` (`make gate PRESET=msvc-debug LINT_SKIP=1`) is the explicit opt-out for a Windows host — a change made there is linted for the first time in CI, and a lint failure there is a Windows-side gap, not a flaky check. Format the code (`make format`, if `clang-format-22` is installed) or run the gate on Linux before pushing.

`make asan`, `make tsan` and `make coverage` are `gcc-15-*` presets and do not exist on Windows; the sanitizer step of the task loop is skipped there and is covered by CI's Linux jobs. Sanitizers run on every pull request and on every push to `main` (`sanitizers` in `on_pr__main.yml` and `on_push__main_build_n_coverage.yml`, the same shared reusable the release calls), so a sanitizer failure fails the PR that caused it. The ASan preset keeps `-fno-sanitize=vptr` on purpose: TDLib is built without RTTI, so the `typeinfo` the check would reference for every downcast does not link ([ARCHITECTURE § Build and Test](docs/ARCHITECTURE.md#build-and-test)).

### Compiler warnings

Every first-party target — each domain and its tests through `aw_smlq_sfw__add_domain`, the app targets by hand — gets `aw_smlq_sfw__warn()` in `cmake/aw_smlq_sfw__add_domain.cmake`: `-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion` on GCC/Clang, `/W4 /permissive-` on MSVC. They are **errors in CI** (`$CI` set, the signal `make lint` reads): `SMLQ_WARNINGS_AS_ERRORS` defaults to `ON` there and `OFF` locally, so a half-finished edit still compiles while you work; `-DSMLQ_WARNINGS_AS_ERRORS=ON|OFF` pins it either way, and the CI build is the one that refuses a warning. Fix a warning at its cause — rename the shadowing local, cast the signed flag constant explicitly, delete the dead function — never with a `#pragma` or a `-Wno-` (rung 0 of the task loop). GCC's `-Wshadow` is stricter than clang's: it flags a constructor parameter or a lambda local that hides a field or an enclosing local, so a clean clang tree can still fail the `gcc-15` CI job; `make test PRESET=gcc-15-debug` is in the task loop for build changes for that reason. Third-party headers never warn under `-Werror`: every dependency is an imported target, and CMake treats an imported target's include directories as `SYSTEM` by default (the `SYSTEM` property is true for imported targets), which is `-isystem` on GCC/Clang — so nothing marks them `SYSTEM` by hand, and a `NO_SYSTEM_FROM_IMPORTED` on a consumer would undo it.

### Platform rules that the toolchain enforces

- **`std::is_standard_layout_v` is false on MSVC Debug for any struct holding a standard container**, `std::string` included: the Debug STL keeps iterator-debug bookkeeping in a base class. `offsetof` on such a type is ill-formed. `core::events::HasTraceFirst<T>` therefore checks the `trace_id` member everywhere but its position only for a standard-layout type — on MSVC Debug a misplaced `trace_id` compiles, and the clang/gcc gates catch it. Do not write `offsetof` on a message type outside that concept.
- **`std::is_standard_layout_v` is true for the same types on MSVC Release** (the Debug-only iterator bookkeeping is the cause; the Release STL has no such base class — expected from the STL's design, not yet observed on a real `msvc-release` build). A check that passes in `msvc-release` therefore says nothing about `msvc-debug`; when a change is compiler-specific, build both.
- **Tests must not carry `#ifndef _WIN32`.** A test that needs POSIX goes in a POSIX-only test source (`tests/posix_test.cpp`, added under `if(BUILD_TESTING AND NOT WIN32)`), so it is compiled on Linux and simply absent from the Windows build rather than skipped by a preprocessor branch.
- **The other OS's `platform` halves are compiled by the Windows and Linux CI jobs**, not by the host: `make lint` syntax-checks the twin the host cannot build, and `app/tests/tdlib_leak_probe.cpp` guards the TDLib include boundary on both. A Windows half that has never run on real Windows is a fail-closed stub with a `ponytail:` note.

## Task loop

Backlog tasks are `todo/NNN-*.md`. One task = one commit; never batch tasks and never commit half a task.

1. Start from a clean tree (`git status --short` prints nothing). The task's Acceptance Criteria are the definition of done.
2. Iterate with `make quick DOMAIN=<domain> PRESET=<preset>` (`clang-22-libcxx-debug` on Linux, `msvc-debug` on Windows); add `CTEST_ARGS='-R "<regex>"'` for one case.
3. Before committing, run `make gate PRESET=<preset>`. The gate always covers the whole repository: Ninja rebuilds, relinks and re-lints exactly what the diff reaches, and `rules-check` fails it when `docs/DOMAIN_RULES.md` is stale or cites a test case that no longer exists. Never narrow it by hand, never replace it with `make quick`, never skip it for a docs-only change (an unchanged tree passes in about 20 s). On Windows the gate cannot lint (see § Toolchains): run `make gate PRESET=clang-22-libcxx-debug` on Linux before pushing, so the change is linted before CI does it.
4. Run the extra checks the diff calls for, in addition to the gate:

   | The diff… | Also run |
   |---|---|
   | touches threads, mutexes, coroutines, shutdown or lifetime order, or the task names a sanitizer | `make asan && make tsan` (Linux only) |
   | touches `CMakeLists.txt`, `cmake/`, `CMakePresets.json`, `conan/`, `Makefile` or compiler-specific code | `make test PRESET=gcc-15-debug`, and on Windows `make test PRESET=msvc-debug` on the other OS too |
   | touches `scripts/` | every target that calls the script changed (`make lock-check`, `make smoke`, `make coverage`, `make deps`) and its unit tests under `scripts/tests/` (`make lint` runs them, so the gate covers them); the gate lints nothing else under `scripts/`, so a broken script can sit under a green gate |
   | the task names coverage | `make coverage` (Linux only) |

5. Fix a failure at its cause. Do not silence it (new `NOLINT`, relaxed `.clang-tidy`, deleted or loosened test, raised timeout) unless the task itself asks for that. If a criterion cannot be met, stop and report.
6. Commit once: the change, its tests, the doc updates and the deletion of the task file, with a Conventional Commit message.
7. Before any push: `make test PRESET=gcc-15-debug && make asan && make tsan` on Linux, and `make test` on Windows when the diff touches compiler-specific code or the build.

`make tsan` failing with `failed to set personality` or `unable to disable ASLR` means the container blocks TSan: stop and report, it is not a pass.

A gate that runs longer than five minutes is a defect, not something to wait out: check for the `ld.lld not found` CMake warning and for `.ddi` steps in the build output.

## Generated release artifacts

`CHANGELOG.md` is generated and owned by the GitHub Actions release pipeline. Agents must not edit it or add entries to it in feature, fix, refactor, test, or documentation commits. Change the release workflow or its inputs when the generated content needs to change; edit `CHANGELOG.md` only when explicitly changing the generator or when the user explicitly requests a generated-output update.

## Conventions

### Logging

**Use `Trace/Debug/Info/Warn/Error/Critical` from `lib/infra/telemetry/include/telemetry/logger.hpp`.**
The struct-based API captures `std::source_location` automatically; calling it needs no macros or `using namespace`.

**Log aggressively.** Do not be afraid to log everything that could help diagnose state and reproduce a bug. A log line costs nanoseconds; debugging without context costs hours. When in doubt, log it.

**A log call never throws.** The arguments' formatters are user code, so `Log` catches everything: the record is dropped and the failure is reported on stderr (`logger: record dropped — formatting threw at file:line: …`), never through a sink. A log call is therefore safe in a destructor or a `noexcept` path.

```cpp
#include "telemetry/logger.hpp"

namespace tel = aw::smlq_sfw::telemetry;

tel::Trace("enter handle_update: update_id={} client_id={}", update_id, client_id);
tel::Debug("chat_id={} sender={} text='{}'", msg.chat_id, msg.sender_user_id, msg.text);
tel::Info("auth ready: self_user_id={}", self_user_id);
tel::Warn("flood-wait {}s on chat {}, pausing bucket", wait_sec, chat_id);
tel::Error("sendMessage failed trace_id={}: {}", trace_id, err.message);
tel::Critical("event bus drain timeout — initiating shutdown");
```

Log level policy:

| Level      | When to use |
|------------|-------------|
| `Trace`    | Every branch, loop iteration, coroutine suspension point, state machine step |
| `Debug`    | Key values: IDs, counts, intermediate results, resolved config |
| `Info`     | Lifecycle transitions: startup, auth ready, first message, shutdown |
| `Warn`     | Recoverable anomaly: rate-limit paused, config key missing with fallback, empty optional |
| `Error`    | One operation failed, process continues: TDLib call rejected, handler threw |
| `Critical` | Process cannot continue: bus/DB init failed, unrecoverable state |

**Default level in production: `Info`. Lower levels via `tel::Logger::SetLevel(tel::LogLevel::Debug)`.**

Do not use:

```cpp
std::cout << ...       // ❌
printf(...)            // ❌
fmt::print(...)        // ❌ for diagnostics
spdlog::info(...)      // ❌ bypasses our sink configuration
```

Log enough that a bug is reproducible from the log alone without attaching a debugger.

**Never log a secret at any level** — the log is persisted to the file and shipped, and `Trace` is one restart away: `tg://login?token=…` QR login links (whoever opens one first owns the session — it goes to the operator's terminal through the QR renderer or its stderr fallback only), login codes, 2FA passwords, `telegram.api_hash`, `telegram.phone`, `telegram.tdlib_db_key` (the session database key: the log may state its length and whether one is set), and the secret and credentials inside `telegram.proxy` (log a proxy as `server:port (kind)`). A rejected credential is logged by its kind and TDLib's error code, never by its value. A test that feeds a known secret asserts it is absent from every captured line (`LogCapture` in `channel_tg`'s tests).

### String formatting

**Always use `fmt::format` for string construction — and the logger formats with the same library** (`telemetry/logger.hpp` takes a `fmt::format_string`), so a type that appears in a log line and in a built string carries one specialisation, `fmt::formatter<T>`; never a `std::formatter` beside it.

```cpp
#include <fmt/core.h>

auto s   = fmt::format("trace_id={} chat={}", trace_id, chat_id);
auto hex = fmt::format("{:016x}", raw_value);  // zero-padded 16-char hex
```

Do not use:

```cpp
std::format(...)       // ❌
std::to_string(...)    // ❌ for anything logged or returned as a message
std::ostringstream     // ❌
```

`fmt::print` is allowed only for final user-facing CLI output (not log or diagnostic messages).

### Error handling

- Return `std::expected<T, core::Error>` from non-void functions that can fail.
- Use stable error codes from `core::ErrorCode`; never stringify an ad-hoc reason as the only record of failure.
- Log at `Error` or `Critical` before returning an error up the call chain.

### Types

- Name ids with the core aliases — `core::UserId`, `core::ChatId`, `core::MessageId`, `core::TraceId` — and never with a raw `int64_t` or `std::string` at a module boundary. They are aliases, not distinct types (`types.hpp`): a `ChatId` passed where a `MessageId` is expected compiles, so the compiler does not check argument order — the names are for the reader, and a signature that takes two ids of different kinds is where to look twice.
- A trace id is never built by hand. It comes from a source in `core/trace_id.hpp`: `make_random_trace_id_fn()` in production, `SequentialTraceIdSource` (or its `for_index(n)`) in tests. That is where the 16-lowercase-hex format is enforced; `core::is_trace_id` is the oracle a test checks a producer with.

### Metrics and health

Domains report through `core::ITelemetry` (injected `shared_ptr`; a plain `core::ITelemetry` is the no-op `app` passes when telemetry is disabled), never through prometheus types. Label values are enums (`ReceiveStatus`, `SendStatus`); never label by chat/user id or free text. `telemetry::Telemetry` serves `/metrics` and `/health` on `metrics_bind`; the container health check requires both `tg_health_authorized 1` and `tg_health_connected 1` — authorized alone is true for a session whose network is blocked. A new metric: add a method to `ITelemetry`, implement it in `telemetry/src/metrics.cpp`, document it in README and ARCHITECTURE.

### Logger lifecycle

Call once per process, in `app::run()`:

```cpp
telemetry::Logger::Init("smlq_sfw");  // console sink; before config.json, so a config error has a console
// ... load_config ...
telemetry::Logger::OpenFile(cfg.logging.file, cfg.logging.max_size_mb, cfg.logging.max_files);  // "" = stdout only
// ... event loop ...
telemetry::Logger::Shutdown();  // flush all sinks before exit
```

`Init` is the console sink and the flush policy: `Warn` and above are written through before the call returns, the rest once a second. `OpenFile` attaches the rotating file sink from `config.json` — appended to on every start, never truncated, rotated into `smlq_sfw.1.log`, `.2.log`, … with `logging.max_files` kept — or leaves the logger console-only when the path is empty or the file cannot be opened (a `Warn`, never a failed start). A host that calls `run_configured()` directly makes both calls itself. Every record carries the thread id: lines from the receive thread and the pool threads interleave, and a record that cannot be attributed to a thread cannot be put back in order.

### No direct cross-domain calls

Events cross module boundaries through `aw::tobus::IEventBus` only; a domain takes it as `std::shared_ptr`, never names `InProcessBus` (only `app/src/runtime.cpp` constructs the transport), and a module's `DEPS` may link only the layers its own layer allows (table above), plus `aw::aw_tobus` and the infrastructure libraries. Two things the folder cannot say: `telemetry/logger.hpp` is the one `infra` header every layer includes directly (diagnostics never ride the bus), and a `shared/` capability with no domain knowledge (the QR encoder) is a leaf, never a `core` header — `core` is contracts. `core` links no domain and no bus. The graph and the rules are in [docs/ARCHITECTURE.md § Domain Boundaries](docs/ARCHITECTURE.md#domain-boundaries).

Channels publish `core::channel::MessageReceivedEvent`; Brain publishes `core::channel::SendMessageCommand`. Brain has no direct dependency on `channel_tg` and no TDLib include. **A Brain feature is a `Handler<T>`** (`brain/handler.hpp`): one class, one `handle(T message, CancellationToken)` coroutine holding the business rule, added to the `Orchestrator` by `create_orchestrator` (production) or a test. Never subscribe, `co_spawn`, catch, or check cancellation around a `co_await` inside a handler — `HandlerRunner` does all of that once, and owns the ordered `stop()`. The message is by value on purpose: the coroutine outlives the bus's delivery frame. The runner also orders a handler's work per chat and bounds it: messages are queued per `chat_id` sorted by `message_id`, the drain loop first `co_await`s the bus's `drain()` (every delivery started before it has run its enqueue-only callback) before taking the lowest id, and `HandlerLimits{max_inflight, max_queue_per_chat}` caps what the runner holds — overflow is a `Warn` with the dropped message's `trace_id`. The bus itself promises no ordering (workers race for the subscriber's mutex), so a handler must never rely on delivery order; an order a feature needs is one the message carries. A new interaction is a struct in `core/events/<kind>.hpp` (`channel.hpp` for events a channel publishes, `messaging.hpp` for commands it executes; `trace_id` first, checked by `static_assert(events::HasTraceFirst<T>)`) plus `publish<T>` / `subscribe<T>` with the `Subscription` cancelled in the consumer's `stop()`, never a method on another domain's interface. Queries that need a result and metric observations stay on injected `core` interfaces (`ITelemetry` today; `ILLMClient` and `IMemoryStore` are declared by the phases that first call them). The bus therefore carries two kinds only: an **event** (`…Event`, a fact, any number of consumers) and a **command** (`…Command`, an order, exactly one executor); a **query** — anything whose caller needs the answer — is a coroutine method on a `core` interface the owning domain implements, never a `…Request`/`…Response` pair on the bus (PROJECT_CONTEXT decision 7).

### OS-specific code

Every line of code that needs a POSIX or Win32 header lives in `lib/shared/platform`, never behind an `#ifdef _WIN32` anywhere else. One OS primitive per trio: `include/platform/<name>.hpp` declares it in `aw::smlq_sfw::platform`, `src/posix/<name>.cpp` and `src/win32/<name>.cpp` each implement it whole, and `PLATFORM_SOURCES` in `lib/shared/platform/CMakeLists.txt` names the feature; CMake compiles exactly one twin per host and fails the configure when the other is missing. Common code calls the declared function and stays free of preprocessor branches. This includes test support: a test header that needs the environment or a captured stdout calls `platform::get_env`/`set_env`/`unset_env` or `platform::CaptureStream` — `app/tests/test_env.hpp` is a thin Catch2 adapter over them with no `#ifdef`, and a new OS need in a test is a new trio, never a branch in the test. `platform` links nothing (`DEPS` empty) and never logs — `telemetry` itself depends on it — so a primitive returns what happened and its caller logs it. Both halves are compiled by CI (Linux and Windows jobs) and `run_command` is asserted on both (`posix_test.cpp` / `win32_test.cpp`), but a Windows half that has never been exercised against the real OS — interactive console, echo suppression — is a fail-closed stub with a `ponytail:` note, never an untested implementation. On MSVC the CRT's "secure" variants are the ones `/W4` accepts (`fopen`, `_wopen`, `getenv` are C4996): a Win32 twin uses `getenv_s`/`_putenv_s`/`_wsopen_s`, and `make lint` skips a twin that includes `<io.h>`/`<share.h>` or calls one of those, since they exist only in the UCRT and a check against glibc would fail on the declaration, not the code.

### Constructor injection and the composition root

A domain class never builds a collaborator: the bus, telemetry, storage, LLM/HTTP/TDLib clients, clocks, sleepers, random sources and filesystem access all arrive through the constructor as `std::shared_ptr<Interface>` or `std::function`, and only `app/` (plus a domain's own production factory such as `channel_tg::create_channel` or `brain::create_orchestrator`, which `app` calls) decides which concrete object fills each slot. No `std::make_shared`/`std::make_unique` of a service inside a domain class, no member of a concrete IO type, no default argument that constructs a collaborator (`telemetry = std::make_shared<core::ITelemetry>()` hides the decision — `app` passes it), and no ambient state: no `std::chrono::*::now()`, no `static` RNG, no `getenv`, no process singleton. `telemetry/logger.hpp` is the one sanctioned global. A seam only the owning domain swaps (QR renderer, console input, `ITdClient`, steady clock, sleeper, delay policy) is a `std::function` alias or tiny interface in that domain's `src/`, never a new `core` interface; a seam another domain also implements goes to `core`. Details and the per-class seam table: [docs/ARCHITECTURE.md § Constructor Injection](docs/ARCHITECTURE.md#constructor-injection-and-the-composition-root).

### TDLib threading

`ClientManager::receive()` must be called from a **single dedicated `std::thread`**, never from a coroutine or pool thread.
`co_spawn` changes threads on every resume — using it for the receive loop causes simultaneous receives and a segfault.
The correct pattern is:

```cpp
/* CORRECT — dedicated thread */
receive_thread_ = std::thread([this]() {
    while (is_running_) {
        auto response = client_->receive(0.1);
        ...
    }
});

/* WRONG — receive() from co_spawn hops threads on resume */
// co_spawn(receive_loop());
```

Stop the loop before destroying the client, and close TDLib explicitly first: `stop()` only sets `closing_` and joins; the receive loop itself runs `shutdown_step()` — wait for the sends still pending, send `td_api::close`, keep receiving until `authorizationStateClosed`, each within `kShutdownStepTimeout` on the injected clock — so everything it decides is on one thread and nothing is published across threads. A client destroyed before TDLib confirmed the close makes `~ClientManager` close it in a loop with no bound, which is why `stop()` destroys the client only after the join, and logs it. The loop's exit is what `stop()` joins; never destroy `ITdClient` while the receive thread runs. The thread is also its own exception boundary: `receive_one()` — the housekeeping checks, one `receive()` and the dispatch — runs inside a `try`, and `iteration_failed()` logs what threw at `Error` under `bus_publish_fail` with `req`, `object_id` and the streak `n/telegram.receive_failure_limit`; a response handled cleanly starts the streak over (an idle receive does not), the limit in a row is a terminal `ChannelErrorEvent` through `report_terminal()`, and `shutdown_step()` runs outside the `try` so that a failing loop still lets `stop()` finish.

**The message filter infers nothing from an id.** A chat's type is what `updateNewChat` said and a sender's what `updateUser` said; TDLib guarantees both updates before the id appears in any message, so the channel keeps the two maps and drops a message whose chat or sender it has not been told about until they are — a sign or range test on an id is a guess about TDLib's encoding and never a substitute for the type. Only `chatTypePrivate` with a `userTypeRegular` sender reaches the allowlist: a bot or a deleted account is dropped even where the allowlist admits it, because a bot that is a contact would answer every reply with a message of its own.

`start()`/`stop_accepting()`/`stop()` follow the `Lifecycle` state machine in `TgChannel` (`idle → starting → running → quiescing → stopping → stopped`, guarded by `lifecycle_mutex_`): repeated calls are logged no-ops, `stop()` waits for a `start()` still in flight so no thread outlives it, and a stopped channel is not restartable (TDLib needs a fresh client) — build a new one. `stop_accepting()` is the composition root's first shutdown step (inbound traffic ends, commands go on, terminal failures are no longer reported); `stop()` is its last, after the root drained the bus — the channel never drains itself. Never hold `lifecycle_mutex_` across a `co_await`.

`TgChannel` never touches `td::ClientManager` directly: it talks to the `ITdClient` seam ([src/td_client.hpp](lib/domains/channel_tg/src/td_client.hpp)), created by the injected `td_client_fn` in `start()`. `src/td_client.cpp` is the only translation unit that includes `td/telegram/Client.h`; keep it that way. `Td::TdStatic` sits in `channel_tg`'s `PRIVATE_DEPS`, so no other domain can even include TDLib — `app/tests/tdlib_leak_probe.cpp` stops compiling if that ever changes. A request issued before the client exists is a programming error and is logged at `Error`.

**Never read the console from the receive thread.** `WaitCode`/`WaitPassword` only call `TgChannel::request_prompt()`, which hands the request to the channel's prompt thread; that thread calls the injected `auth_input_fn` (console provider in production, fake in tests) and sends the TDLib request. A provider receives the channel's `std::stop_token` and must return promptly once stop is requested — `stop()` joins the prompt thread and is expected to stay bounded. Every request is tracked by query id with its kind, chat and `trace_id` in one bounded table, and a response is applied by what was asked — never by the result's type, which would hand the first future call that also answers `user` or `users` the own id or the allowlist. A rejection is one `Error` line naming the request kind, `trace_id`, chat id, TDLib code and message under a `core::ErrorCode` (`channel_send_fail` for a refused send, `channel_rate_limit` for a 429); a request the channel's own limiter drops (`sendMessage` behind `telegram.message_rate` per chat, everything outbound behind `telegram.outbound_rate`, anything during a 429 pause) is a `Warn` line with the same trace, chat and `channel_rate_limit`, never a silent return; `sendMessage`'s provisional answer is remembered by message id, so `updateMessageSendSucceeded` / `updateMessageSendFailed` are logged under the trace the message was sent with. `authorizationStateWaitPhoneNumber` is answered by the QR request, or by `setAuthenticationPhoneNumber` with `telegram.phone` when it is set: the login is chosen in `config.json`, never by what goes wrong at runtime, so there is no QR-to-phone fallback and a number Telegram rejects is terminal with the setting named. `validate_config` checks the number's shape (`+` then 5-15 digits) by name, never by value; the number, like the code and the password, is never logged. TDLib answers a wrong code or password with an error and stays in the state, so a rejected code or password is asked again up to `telegram.auth_max_attempts` times, while anything a retry cannot fix (rejected `setTdlibParameters`, QR or phone-number request, expired code, a state with no handler) is terminal `channel_auth_fail` with the operator action in the message.

### Configuration

All settings, secrets included, live in `config.json` (parsed by `core::parse_config`, nlohmann `..._WITH_DEFAULT`; defaults are the struct initialisers in `core/config.hpp`). No `.env`, no env-var settings; the only env input is `SMLQ_CONFIG_PATH` (config file location). Never log `telegram.api_hash`/`phone`, login codes, 2FA passwords or the secret and credentials inside `telegram.proxy` — the channel logs a proxy as `server:port (kind)`. The TDLib session database key is `telegram.tdlib_db_key` (hex, decoded by `core::parse_tdlib_db_key`; empty means TDLib's published default key, which the channel warns about). The session directory itself is made owner-only through `platform::ensure_private_directory`, never `std::filesystem::create_directories` directly. A key the loader does not know is a `config_invalid` error naming its dot path (`unknown key 'telegram.nmae'`), never a silent default, so a setting is not added before the feature that reads it: the `llm`, `tts`, `image` and `storage` sections once parsed here were removed unread. New setting: add the field to the struct, its macro and its key in the key table next to it (all in `core/config.cpp`), `validate()`, `config.json.example`, the README table, and the default in `config_test.cpp` — which pins every default against the README's literal and asserts that `config.json.example` carries it.

### Dependencies

Third-party libraries are Conan requirements in `conan/conanfile.py`. To add one: add `self.requires(...)`; run `make lock PRESET=gcc-15-debug` (after `make deps`) and commit the regenerated `conan/conan.lock` — it pins every ConanCenter recipe of the closure, transitive ones included. `make lock` is the one explicit refresh (unlocked graph, Conan `--update`); `make lock-check` (CI's lint job runs it on every PR) never updates — it resolves against the committed lock, so a newer ConanCenter release is not drift while a `conanfile.py` that disagrees with the lock is — and fails until the two match on every recipe's `name/version`. A direct requirement added or removed while another package still provides it changes no closure and is not reported. Then `find_package` it in the root `CMakeLists.txt` and add the target to the `DEPS` of every domain that uses it. The first-party recipes stay out of the lock on purpose — `aw_tpl`/`aw_tobus` float on their default branch and `tdlib` is pinned by the commit and sha256 in its own recipe — for the reasons in [ARCHITECTURE § Build and Test](docs/ARCHITECTURE.md#build-and-test); do not "fix" that by adding them. `DEPS` are public (their headers reach every consumer of the domain); `PRIVATE_DEPS` are implementation-only — the include path stops at the domain's own `src/` and `tests/`. Use them whenever a library is an implementation detail, as `Td::TdStatic` is for `channel_tg`.

Never start an external program through a shell (`std::system`, `popen`): build an argument vector and pass it to `platform::run_command`, and inject the launcher so tests use a fake and spawn nothing.

**Build metadata:** `smlq_sfw::build_info` — the generated `smlq_sfw/build_info.hpp`, namespace `build`, written by the root `CMakeLists.txt` on every build — carries `kVersion`, `kGitRevision` and the configure-time toolchain. Whatever names the build reads it: the `--version` text, the start-up `Info` record, TDLib's `application_version_`. A version string is never typed a second time.

Available to any domain: `ctre::ctre` (compile-time regex, `#include <ctre.hpp>`). A malformed regex fails the build; note that ctre, unlike PCRE, rejects a bare `-` before `]` — write `\-` — and reads a `]` right after `[^` as an empty class, not as a literal — write `[^\]]`.

### Compose

`compose.yml` is the whole service graph; `compose.dev.yml` and `compose.prod.yml` only override it. A service no code calls yet sits behind a profile (`--profile cpu|gpu|comfyui|tts`), and `depends_on` is declared only by the feature that calls the service — Alpha 1 declares none, so `docker compose up` starts the bot alone and an absent or loading model server never holds its start. The CPU and GPU llama.cpp servers are two services (`llama-server-cpu`, `llama-server-gpu`) in the `cpu` and `gpu` profiles, never one service with two: Compose merges `profiles` by appending. Every image is pinned by version tag, or by digest where upstream publishes none (`comfyui`); `smlq_sfw`'s tag is the release `VERSION` names — bump both in the release commit. Verify a change with `docker compose -f compose.yml config` with no profile and with each profile, for the dev and prod combinations too. The workflows under `.github/workflows/` pin every third-party action by commit SHA with the release it names in a comment — the same SHA in every workflow, bumped by resolving the tag — while the reusable workflows (`ai-warevo/.github/...@main`) and the CI image tags float by owner decision; the PR workflow passes the same `docker_image_prefix` as `main` and the release, and a job gets `packages: write` only when it pushes to GHCR. The production image (`docker/Dockerfile.prod`) sets no `TZ` (the environment's, compose's) and installs each library the release binary dynamically loads by name — extend that list when a new Conan requirement links a shared library. The dev image (`docker/Dockerfile`, built by `compose.dev.yml`) carries every tool the task loop names — both toolchains, `gperf` for TDLib's configure, `gcovr`, CMake ≥ 4.3, and Python 3 for the `scripts/` helpers — and bakes TDLib for both toolchains; a tool the Makefile gains is added there in the same change.

## Comments

- **English only:** All comments, commit messages, and documentation must be in English.
- **Explain "Why", not "What":** Delete comments that narrate code (e.g., `// increment i`, `// null check`); keep only those explaining intent, business logic, non-obvious edge cases, or architectural constraints.
- **Prefer block comments:** Use `/* ... */` for multi-line or standalone comments; use `//` only for rare, ultra-short inline notes or tool directives (`// NOLINT`, `// clang-format off`).
- **No commented-out code:** a commented-out declaration is a contract the compiler does not check, and one that drifts from the design documents unnoticed. Planned API is described in `docs/` (the phase documents' Target Modules & Interfaces) and lands as compiling code with its first caller.
- **A `NOLINT` names an enabled check and states its reason:** clang-tidy ignores the text after `NOLINT(check)`, so `// NOLINTNEXTLINE(check) — why` keeps the marker one line (within 120 columns; a longer reason goes in a block comment above, `NOLINTBEGIN`/`NOLINTEND` fences a region). A marker for a check `.clang-tidy` disables is deleted, not kept as documentation: it suppresses nothing.
- **Doxygen headers:** Use `/** ... */` only for public API, classes, or functions that need external documentation.

## Testing

- **Always test locally** before claiming it works: `make gate PRESET=<preset>` must end with `GATE PASSED` on the host's toolchain (`clang-22-libcxx-debug` on Linux, `msvc-debug` on Windows). CI is a gate, not a debugger.
- **`.clang-tidy` enables every check and subtracts:** each `-check` line names what the check would flag in this repository and why that is not a defect; a check with nothing to flag is left on. A new exclusion is a reviewed line in that file with its evidence, never a default, and a finding in the code is fixed at its cause or carries a reasoned `NOLINT` (§ Comments). `HeaderFilterRegex` is anchored on `app/` and `lib/<layer>/`, never on the checkout's directory name, and a public header is analysed only through a translation unit that includes it.
- **No test hooks in production classes:** `TgChannel` is file-local and has no test interface. Tests build it with `make_channel` ([src/tg_channel_factory.hpp](lib/domains/channel_tg/src/tg_channel_factory.hpp)), where every environment dependency (QR renderer, console input, TDLib client, steady and wall clock, trace-id source) is a constructor injection, and drive the real `start()`, receive loop and `stop()` through `testing::FakeTdClient` in `tests/testing.hpp`: queue an update, then `FakeTdClient::wait_idle()` and `bus->drain()` before asserting on sent requests, bus events or the recording telemetry. Test support lives under a domain's `tests/`, never under `include/`. Never add a setter, flag or second interface to a production class to make a test easier — add an injection or assert through a surface that already exists.
- **Every test case asserts something production code did:** a state it reached, a request it emitted, a record it logged. A case that is `SUCCEED()` or `REQUIRE(true)` alone, a struct copied and compared with itself, or a helper the test file defines and then tests against literals is not a test — delete it or turn it into one. A test file never carries a copy of production logic (a predicate that *checks* output, a regex or a table, is an oracle and is fine), and a dependency's behaviour (`tobus`, TDLib) is tested by the dependency, not here. A module with no behaviour is not in the tree (§ Repository layout): every module has a test binary, so the test count in `ctest` counts tests.
- **Keep this file up-to-date:** When introducing new rules, patterns, or libraries, update AGENTS.md in the same commit.
