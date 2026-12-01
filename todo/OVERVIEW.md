# smlq_sfw — Sequential Implementation Plan

## Goal

Implement the approved infrastructure foundation and Alpha 1 without changing the accepted repository layout. Work is strictly sequential: finish one task, run its checks, review its diff, then start the next task.

## Accepted baseline

- Keep `app/` + `lib/<domain>/`.
- Keep real targets `smlq_sfw`, `smlq_sfw_app`, and `smlq_sfw::<domain>`.
- Use C++23, CMake 4.3 presets, Conan 2, and Clang 22 as the primary LLVM toolchain.
- Existing `.clang-format`, `.clang-tidy`, Conan packages, Makefile, and shared GitHub Actions are reused.
- Do not run the generator again.
- Do not create `src/` or `include/smlq/` at the repository root.

## Task Plan

- [x] **Task 01 — Baseline audit**: record the current build/test/lint state without modifying source files. (`todo/01-baseline/task_01.md`)
- [x] **Task 02 — tpl/tobus integration**: add real `aw::tpl` and `aw::tobus` targets to the existing CMake graph. (`todo/02-tpl-tobus/task_01.md`)
- [ ] **Task 03 — TDLib integration**: add pinned TDLib discovery/build support and make `Td::TdStatic` available. (`todo/03-tdlib/task_01.md`)
- [ ] **Task 04 — Docker and Compose**: implement cacheable Clang 22/TDLib images and dev/prod Compose workflow. (`todo/04-docker-compose/task_01.md`)
- [ ] **Task 05 — CI finalization**: connect the existing lint/build/test workflow to the new dependency and Docker setup. (`todo/05-ci-finalization/task_01.md`)
- [ ] **Task 06 — Alpha 1**: implement Telegram auth, filtering, event bus, echo, presence, and observability. (`todo/06-alpha1/task_01.md`)
- [ ] **Task 07 — Alpha 1 review**: review Task 06 against contracts and fix only verified defects. (`todo/07-alpha1-review/task_01.md`)

## Dependencies

```text
Task 01 → Task 02 → Task 03 → Task 04 → Task 05 → Task 06 → Task 07
```

No tasks may run in parallel. The owner of each task must report changed files and checks before the next task starts. If a task fails, create a corrective follow-up under the same task directory or fix it before proceeding; do not skip ahead.

## Common completion protocol

1. Read the task file and every file listed under **Read first**.
2. Confirm the dependency task is complete.
3. Change only the files listed under **Allowed to change**.
4. Do not modify `docs/character_spec.md`, unrelated agents, or the accepted root layout.
5. Run every command under **Checks**.
6. Inspect `git diff` and report changed files, checks, and any remaining limitation.

## Risks

- TDLib is expensive to build; keep it in a cacheable Docker layer and do not rebuild it on source edits.
- `tpl` and `tobus` use their own CMake dependency logic; avoid duplicate targets or two copies of `aw::tpl`.
- Docker and Compose changes can conflict with existing CI image assumptions; validate rendered Compose configuration before building images.
- Alpha 1 must not copy the monolithic reference implementation into production code; use it only to verify TDLib call names and auth flow.
