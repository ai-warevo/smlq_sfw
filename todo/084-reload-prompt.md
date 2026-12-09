# 084 — brain,app: the system prompt reloads without a restart

**Status: decided, not implemented.**

## Why

Tuning the persona currently costs a session logout. [MVP Live reload](mvp_reload.md) § Reload applies the safe
part of an edit in flight: the system prompt first, because it is read per generation, so one validated swap reaches
the next reply.

## Acceptance Criteria

1. `IPromptSource::current()` is declared in `lib/domains/brain/include/brain/prompt_source.hpp` (Brain's public
   contract, since the app implements it) and `LlmHandler` asks it per generation; today's captured `llm.system_prompt`
   becomes the source's initial value.
2. `app/src/config_reload.{hpp,cpp}` owns one watcher thread built on task 083, debounces 250 ms, re-reads on rename or
   atomic replace, and applies a replacement only after the existing `load_config_file`/`validate_config` accepted it;
   the thread is started after `build_graph` and joined in the shutdown order before the final drain.
3. A replacement that fails validation changes nothing and logs one `Error` with `CONFIG_RELOAD_FAILED` and the rule
   that broke — the setting name, never its value.
4. `llm.system_prompt` is swapped into the app's `IPromptSource` implementation, so the next reply uses it; every other
   changed key is refused for this phase with one `Info` naming the key as restart-only (the reloadable set grows in
   task 085).
5. `config_reload_total{result}` is served on `/metrics` and listed in ARCHITECTURE § Observability and RUNTIME; the
   log names the changed keys and never a setting's value, secrets included.
6. `app/tests/` pins: a valid replacement is visible to the next prompt build, an invalid one leaves the running value
   untouched, a rename/atomic-replace is seen, and a secret value never reaches the reload log (a log-capture case).
7. `docs/CONFIGURATION.md` § Adding a setting gains the reloadable table with `llm.system_prompt` and the "restart-only"
   default; [ARCHITECTURE](../docs/ARCHITECTURE.md) and [RUNTIME](../docs/RUNTIME.md) name the thread and its bound.
8. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes (the watcher is a thread and the swap is
   shared with the reply path).
9. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
10. One commit: `feat(brain,app): the system prompt reloads without a restart`, deleting this task file.

## Files

1. `lib/domains/brain/include/brain/prompt_source.hpp`, `lib/domains/brain/src/handlers/llm_handler.{hpp,cpp}`,
   `lib/domains/brain/src/orchestrator/orchestrator.cpp`.
2. `app/src/config_reload.{hpp,cpp}`, `app/src/runtime.cpp`, `app/src/wiring/graph.{hpp,cpp}`,
   `app/src/config_loader.{hpp,cpp}` as needed.
3. `lib/infra/telemetry/src/metrics.cpp`, `lib/core/include/core/telemetry/itelemetry.hpp`,
   `lib/core/include/core/error.hpp`, `lib/core/src/error.cpp`.
4. `app/tests/` (a reload test), `docs/CONFIGURATION.md`, `docs/ARCHITECTURE.md`, `docs/RUNTIME.md`.

## Dependencies

- After 083.

## Out of scope

- The log level and the rest of the reloadable set — task 085.
- Swapping the LLM endpoint, the database or any other consumer that has no safe apply path.
