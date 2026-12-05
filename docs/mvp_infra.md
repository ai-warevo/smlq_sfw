# MVP Infra — Phase 0: Scaffold, Docker, CI & Tooling

## Goal

Establish a reproducible C++23 project foundation before feature work: the `smlq_sfw` CLI scaffold, pinned dependencies, fast volume-mounted development containers, production Compose profiles, configuration/secrets handling, and automated formatting, static analysis, build, and test checks. This phase is documentation and design reviewed before implementation.

## Scope

- Keep the existing CMake 4.3 + Conan 2 bootstrap and current `app/` + `lib/<domain>/` layout.
- Integrate sibling `../tpl` and `../tobus`, and add pinned TDLib discovery/build support.
- Build with the active Clang 22/libc++ toolchain; retain the existing Clang 22/libstdc++, GCC 15, and MSVC presets.
- Finish the dev/prod Docker workflow, persistent volumes, environment configuration, and service orchestration.
- Reuse the existing `.clang-format`, `.clang-tidy`, and shared GitHub Actions quality gates; extend them only where new modules require it.
- Do not implement Telegram, Brain, LLM, storage, or media features in Phase 0; define their build and runtime seams only.

## Modules

### Project scaffold

The repository is bootstrapped with this layout (do not rerun the generator during this documentation phase; the per-file map is [ARCHITECTURE § Directory Structure](ARCHITECTURE.md#directory-structure)):

```text
CMakeLists.txt                  # root project (C++23), adds lib/ and app/, checks the domain graph
CMakePresets.json               # clang-22-libcxx-debug, gcc-15-*, msvc-debug/release
Makefile                        # the public targets (quick, gate, test, lint, lock, coverage, smoke, …)
scripts/                        # Python 3 helpers behind the Makefile's multi-step targets
cmake/aw_smlq_sfw__add_domain.cmake
conan/{conanfile.py,conan.lock,profiles/...,recipes/tdlib/}
docker/...
app/{main.cpp,include/app/,src/,tests/}
lib/{core,shared,infra,domains}/<module>/
```

Root CMake creates project `smlq_sfw`, sets C++23, includes the `aw_smlq_sfw__add_domain` helper, links `fmt`, and adds every module under `lib/` and `app`. Each module registered with `aw_smlq_sfw__add_domain` becomes a static library and an alias `smlq_sfw::<module>` (currently `core`, `platform`, `qr`, `telemetry`, `net`, `storage`, `llm`, `channel_tg`, `brain`). `app` builds the static library `smlq_sfw_app`, the executable `smlq_sfw`, and the app tests. New modules are added as new `lib/<layer>/<module>/` subdirectories, not as a redesigned root target set.

### Dependency management

Every dependency is a Conan requirement in `conan/conanfile.py` and an imported target after `make deps`; nothing is wired with `add_subdirectory`:

- `../tpl` and `../tobus` are the sibling repositories behind `aw_tpl/[*]` and `aw_tobus/[*]`. `make install` (`scripts/siblings.py`) checks that each checkout exists — cloning it if missing — and prints the commit it is at; `make create-deps` then runs `conan create` on each, so `find_package(aw_tpl)` / `find_package(aw_tobus)` in the root `CMakeLists.txt` yield `aw::aw_tpl` and `aw::aw_tobus`.
- TDLib is `tdlib/1.8.71` from the first-party recipe `conan/recipes/tdlib/conanfile.py` — pinned by upstream commit and `sha256` — which `make ext-deps` builds into `Td::TdStatic`. The pinned TDLib source is read for its API and `td_api` schema; its example clients are not the production architecture.
- `conan/conan.lock` pins every ConanCenter recipe of the closure; the first-party recipes stay out of it by owner decision. `make lock-check` fails CI on drift. The reasoning is in [ARCHITECTURE § Build and Test](ARCHITECTURE.md#build-and-test).

Do not use floating `main` for application dependencies in release builds. Keep a dependency manifest in CMake and a lock/checksum record for model and image artifacts. The first-party siblings are the one exception, by owner decision: `tpl` and `tobus` are written alongside this project and float on their default branch, and `make install` records the commit each build packaged.

Selected third-party libraries:

| Need | Choice | Build decision |
|---|---|---|
| Formatting/logging | Existing Conan `fmt/12.1.0` + `spdlog/1.17.0` | Reuse the locked packages; the sinks take a text pattern, there is no JSON formatter |
| JSON/schema | Existing Conan `nlohmann_json/3.12.0` | Also enables `TOBUS_ENABLE_JSON` when network event codecs are compiled |
| HTTP | `libcurl` 8.x | Not yet a requirement: `lib/infra/net` is a stub; add it to Conan with the first client that needs it — one shared client wrapper owns deadlines/status mapping |
| Database | SQLite 3.45+ amalgamation or system package | Not yet a requirement: `lib/infra/storage` is a stub; add it to Conan with Beta 1 — WAL, foreign keys, busy timeout; no ORM |
| Metrics | `prometheus-cpp/1.3.0` | Conan requirement; `telemetry::Telemetry` exposes the localhost-bound `/metrics` and `/health` endpoints |
| Tests | Existing Conan `catch2/3.16.1` | Reuse current root CMake registration and `Catch2::Catch2WithMain` |
| Async | `aw::tpl` | First-party Conan recipe `aw_tpl/[*]`, packaged from `../tpl` by `make create-deps`; `Task`, `TaskGroup`, `co_spawn`, `when_all`, cancellation tokens |
| Event bus | `aw::tobus` | First-party Conan recipe `aw_tobus/[*]`, packaged from `../tobus`; `aw::tobus::InProcessBus` in all MVP phases |

Dependencies must compile with the supported Clang 22/libc++, Clang 22/libstdc++, GCC 15, and MSVC profiles; avoid compiler-specific extensions and avoid adding a second coroutine/runtime library.

### Docker images and fast development

Use a multi-stage `Dockerfile` design with a separately buildable cache-heavy base:

1. **`base`** — use the existing Clang 22/libc++ CI image family (with matching Clang 22/libstdc++ and GCC 15 variants), CMake/Ninja, ccache, Git, Python, `qrencode`, SQLite development headers, curl development headers, and CI utilities. Build TDLib once in the cacheable image with `-DCMAKE_CXX_COMPILER=clang++-22`, `-stdlib=libc++`, and `-DTD_ENABLE_JNI=OFF`; install its headers and `Td::TdStatic` CMake package under `/opt/tdlib`. Keep apt and source versions pinned in image build arguments.
2. **`deps`** — `conan create` `tpl`, `tobus` and `conan/recipes/*` (TDLib today; HTTP/SQLite packages when a phase adds them), then `conan install` the lockfile closure into the build tree, all through the same Clang 22 profile. Mount or reuse BuildKit cache directories for Conan and ccache.
3. **`dev`** — copy only dependency manifests and CMake metadata to maximize cache reuse. Set `CC=clang-22`, `CXX=clang++-22`, and use the existing `conan/profiles/clang-22-libcxx` profile. The container command configures/builds/tests in the mounted workspace.
4. **`prod-build`** — compile a Release binary and copy only runtime libraries, the executable, configuration defaults, and health tooling into a small Ubuntu 24.04 runtime image. Do not include compilers, source, or caches.
5. **`prod`** — run as an unprivileged `smlq` user with read-only image layers and writable mounted data paths.

The development workflow mounts the repository at `/workspace`, `./build` at `/workspace/build`, `./data` at `/workspace/data`, and `./db_data` at `/workspace/db_data`. A named `ccache` volume is mounted at `/root/.cache/ccache`. `compose.dev.yml` starts a long-lived `smlq-dev` container and runs `cmake --preset dev` once; edits then use `cmake --build build/Debug -j` without rebuilding the image or reinstalling packages. Reconfiguration is needed only when CMake manifests change. The heavy image and TDLib layer are rebuilt only when toolchain or dependency pins change.

### Compose services and profiles

Commit three Compose documents:

- **`compose.yml`**: the whole service graph — common anchors, networks, health checks, `smlq_sfw`, `llama-server-cpu`, `llama-server-gpu`, `comfyui`, `tts`, and named volumes. A service declares `depends_on` only once the binary calls that service, with `condition: service_healthy` (start order alone is not readiness), and the dependency is added together with the client that makes the call; until then `docker compose up` starts the bot alone.
- **`compose.dev.yml`**: development override with source/build mounts, debug symbols, ccache, and the exposed health/metrics port. The LLM profiles are selected explicitly, as in production; GPU access is opt-in.
- **`compose.prod.yml`**: immutable Release image, restart policy, resource limits, read-only root filesystems where compatible, no source mounts, and backup-compatible `db_data`/`data` volumes.

The LLM has one service per profile: `cpu` runs llama.cpp's `llama-server` with the GGUF model mounted read-only, `gpu` the CUDA image on the NVIDIA runtime with the same HTTP contract on port 6969. Two services rather than one with two profiles, because Compose merges `profiles` by appending — a shared name would join both profiles with whichever image merged last. Enable one. A service no code calls yet (`comfyui`, `tts`) sits behind its own profile until the feature that uses it. Every image is pinned by version tag, or by digest where upstream publishes none (`comfyui`); `smlq_sfw` carries the release `VERSION` names and is bumped with it. ComfyUI receives `ComfyUI-Shared/workflows/` and output storage; TTS runs the selected Piper voice sidecar. SQLite remains inside the `smlq` container in MVP, so no database container is required. If the later PostgreSQL/pgvector migration is approved, add a separate profile and preserve `IMemoryStore`.

Persistent mounts:

```text
./data/tdlib_db       -> /var/lib/smlq/tdlib_db
./data/user           -> /var/lib/smlq/user
./data/models         -> /var/lib/smlq/models (read-only in prod)
./db_data             -> /var/lib/smlq/db
./ComfyUI-Shared      -> /var/lib/comfyui/shared
```

### Configuration and secrets

All settings, Telegram credentials included, live in `config.json` (copy `config.json.example`); the README's [Configuration](../README.md#configuration) table is the reference and `docs/ARCHITECTURE.md` § Configuration describes the loader. There are no environment-variable settings and no `.env`: the one environment input is `SMLQ_CONFIG_PATH`, the location of the file, and `--config <path>` takes precedence over it. The loader (`core::parse_config` + `validate_config`) fails closed before starting TDLib when credentials are absent or invalid, and rejects an unknown key by name instead of ignoring it. A setting for a later phase (LLM, embeddings, ComfyUI, TTS, memory) is added with the feature that reads it, not before.

Ignore `build/`, `data/`, `db_data/`, model files, TDLib session files, generated media, Compose overrides containing secrets, and compiler caches. `config.json` contains secrets: it is git-ignored, mounted read-only into the container, and excluded from the image. Production secrets come from a mounted file or the deployment secret store, never from the image.

### Code quality and CI

Keep `.clang-format` at repository root with the template's LLVM-based style: C++23, four-space indentation, 120-column limit, attached braces, sorted includes, and no namespace reformatting. Keep `.clang-tidy` focused on `bugprone-*`, `cert-*`, `cppcoreguidelines-*`, `performance-*`, and `readability-*`; disable checks that conflict with the existing template or third-party headers. Run tidy against the configured compile database and exclude `build/_deps`, generated TDLib files, and vendored code.

The GitHub Actions workflow reuses the existing shared C++23 workflows and current Makefile commands. Jobs/gates already present are:

1. `format`/lint: `make lint` using the repository's `.clang-format` and `.clang-tidy`.
2. `configure-build`: `make build` with the Conan-generated toolchain and current compiler preset.
3. `test`: `make test` with Catch2 discovery.
4. `coverage`: `make coverage`, with the current PR workflow requiring the configured minimum coverage.
5. Docker/release workflows: existing image and release workflows remain; Phase 0 adds the cacheable TDLib/base layer and dev volume workflow.

The Clang 22/libc++ profile is the primary CI path; Clang 22/libstdc++, GCC 15, and MSVC remain supported presets. No Clang 18 job is required. No CI job uses real Telegram credentials or external production services; fake TDLib/HTTP adapters cover tests.

## Technical Decisions

- The existing `smlq_sfw`, `smlq_sfw_app`, and `smlq_sfw::<domain>` targets remain the stable foundation.
- `tpl` and `tobus` are local sibling checkouts packaged as Conan recipes (`make create-deps`); every third-party resolution is pinned, and nothing uses FetchContent (the first-party siblings float — see above).
- `InProcessBus` is the only enabled transport in Phase 0. `TOBUS_ENABLE_JSON` may be enabled for future network-compatible event traits, but no network broker is deployed.
- TDLib is built in the cacheable base layer because its compile cost dominates iterative builds. Its documented QR/phone/2FA flow is the behavioral reference, while production code remains event-driven.
- SQLite is a file volume in MVP; a database container is deliberately omitted until the PostgreSQL/pgvector scaling decision is approved.
- Dev and prod images share the same compiler/dependency pins but differ in mounted source, user permissions, debug tools, and runtime contents.
- CI validates the same CMake presets and compiler family used by development, so a local successful build is meaningful.

## Target Modules & Interfaces

Phase 0 introduces contracts and build seams, not feature implementations:

- **Build**: root CMake project, `smlq_sfw`, `smlq_sfw_app`, and `smlq_sfw::<domain>` targets, CMake presets, Conan/CMake dependency pins, and test registration.
- **Configuration**: `IConfigProvider`/validated settings object; environment names listed above; no secret values in source control.
- **Runtime**: `IEventBus` adapter holding `std::shared_ptr<aw::tobus::IEventBus>`; default `aw::tobus::InProcessBus` and its `EventBusConfig::on_error` hook.
- **Async**: wrappers use `aw::tpl::threading::tasks::Task<T>`, `TaskGroup`, `co_spawn`, `when_all`, `aw::tpl::threading::CancellationToken`, and `CancellationTokenSource`.
- **External boundary**: `lib/infra/net`'s `HttpClient` behind the typed query interfaces of `core/llm` (`ILLMClient`, `ITTSClient`, `IImageClient`) — one per service, no generic JSON `IExternalService` — and the health gauges on `ITelemetry`; concrete TDLib, LLM, ComfyUI, TTS, and SQLite adapters arrive in later phases.
- **Observability**: one `core::ITelemetry` (the planned `ILogger` / `IMetrics` / `IHealth` contracts collapsed into it — diagnostics ride `telemetry/logger.hpp`, never the bus), with trace/error fields defined in `PROJECT_CONTEXT.md`.
- **Test seams**: fake clock, fake HTTP transport, fake bus, and fake TDLib query/update source; Catch2 v3 targets registered by the current root CMake files.

## Success Criteria

- [ ] The reviewed scaffold parameters are `TYPE=cli`, `NAME=smlq_sfw`, and `NS=smlq`; the repository keeps its existing `app/` + `lib/<domain>/` bootstrap layout and no second generator run is needed.
- [ ] Debug and Release CMake presets select C++23; the existing clang-22/libc++ presets remain valid, and the cacheable Clang 22/libc++ container profile is reproducible for the required toolchain.
- [ ] `tpl` and `tobus` resolve to their real targets `aw::tpl` and `aw::tobus`; Catch2 tests are discoverable through CTest.
- [ ] The base image builds TDLib once and preserves compiler and ccache layers across source edits.
- [ ] Dev Compose mounts source, `build/`, `data/`, and `db_data/`; an incremental source edit rebuilds without image/package installation.
- [ ] CPU and GPU llama-server variants are separate services in the `cpu` and `gpu` profiles; every image is pinned; ComfyUI and TTS have health checks and persistent storage.
- [ ] `config.json.example`, `.gitignore`, `.clang-format`, and `.clang-tidy` are specified and secrets/session/model files are excluded from Git.
- [ ] CI runs format, clang-tidy, Debug build, tests, and Release smoke build using the cached base image.
- [ ] No Telegram credentials, model files, or production data are required by CI.
