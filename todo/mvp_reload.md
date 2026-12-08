# MVP Live reload

## Goal

The operator edits `config.json` and the running bot applies the safe part of it — the system prompt first — without a restart, so personality and mood tuning does not cost a session logout.

## Scope

- A file watcher in `shared/platform`.
- A validated swap in the composition root.
- The small set of settings that can change while the bot runs.

## Modules

### Watcher

- `include/platform/file_watch.hpp` with the POSIX (`inotify`) and Win32 (`ReadDirectoryChangesW`) halves; `poll(timeout)` returns the events, the caller decides what they mean.
- `platform` still links nothing and never logs; a Windows half not exercised on the real OS is a fail-closed stub with a `ponytail:` note.

### Reload

- `app/` owns one watcher thread, debounces 250 ms, and re-reads on rename or atomic replace; the existing 1 MiB cap and `load_config_file` / `validate_config` do the checking.
- A replacement that fails validation changes nothing and logs one `Error` with the rule that broke.
- Reloadable in this phase: `llm.system_prompt` (through `IPromptSource` in `brain/include/brain/prompt_source.hpp` — the app implements the reloadable holder and the handler asks it on every generation; the seam crosses app into Brain, so it is Brain's public contract, not a `core` one) and `logging.level` (a level setter on the telemetry logger).
- Everything else is restart-only and logged with the reason; the reloadable table in [CONFIGURATION § Adding a setting](../docs/CONFIGURATION.md#adding-a-setting) grows only when a consumer gains a safe apply path.

## Observability

- Add `config_reload_total{result}`.
- Add `CONFIG_RELOAD_FAILED`.
- Log the changed keys, never a setting's value — a reload must not leak a secret into the log.

## Technical Decisions

1. Validation precedes any swap: a broken edit leaves the running configuration untouched.
2. The prompt is read per generation, not captured at construction, so one swap reaches the next reply.
3. The reloadable set is small on purpose; a setting joins it when its consumer can be swapped safely, and until then a restart is the documented path.

## Target Modules & Interfaces

- **Platform**: `platform::FileWatch`, `platform::watch`.
- **App**: `app/src/config_reload.cpp`, the reload thread and the validated swap.
- **Brain**: `IPromptSource::current()` in brain's public include — the app implements it, the handler calls it per generation.
- **Telemetry**: the level setter.
- **Metrics/tests**: debounce, invalid replacement, prompt swap visible to the next reply, restart-only refusal, no value in the log.

## Success Criteria

- [ ] A system-prompt edit takes effect on the next reply without a restart.
- [ ] An invalid configuration leaves the running one untouched.
- [ ] A restart-only change is refused with a readable reason.
- [ ] No secret value reaches the reload log.
