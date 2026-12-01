# Task 07: Alpha 1 Review

## Description

Review the completed Alpha 1 implementation against the approved contracts, real `tpl`/`tobus` APIs, TDLib reference calls, tests, and phase acceptance criteria. This is a corrective review, not a feature expansion.

## Context

A separate review catches contract drift before Alpha 2. The reviewer must inspect the implementation diff first and only read architecture sections needed to verify it.

## Read first

- `todo/06-alpha1/task_01.md`
- `docs/mvp_alpha1.md`
- `docs/PROJECT_CONTEXT.md`, **Core contracts**, decisions 1–7, and **TDLib boundary**
- The complete `git diff` from Task 06
- All files changed by Task 06
- Relevant `tpl` and `tobus` public headers
- Relevant Alpha 1 tests

## Allowed to change

- Only files changed by Task 06, or a new focused regression test next to the failing behavior.
- Do not change Docker, Compose, CI, dependency versions, or later phase docs.

## Review checklist

- [ ] Verify `MessageReceivedEvent` and `SendMessageCommand` fields and trace propagation.
- [ ] Verify `EventHandler<T>` returns `Task<void>` and subscriptions remain alive.
- [ ] Verify bus errors go through `EventBusConfig::on_error` and shutdown uses `drain()`.
- [ ] Verify TDLib auth calls and update dispatch match the pinned API/reference.
- [ ] Verify filters run before publishing and cover outgoing, own, backlog, service, scope, and duplicate messages.
- [ ] Verify per-chat rate limit and bounded delay do not block TDLib receive processing.
- [ ] Verify no direct Channel-to-Brain calls exist.
- [ ] Verify logs do not expose API hash, password, QR link, or session data.
- [ ] Verify tests cover every acceptance criterion that can run without external credentials.
- [ ] Run `make lint`, `make build PRESET=clang-22-libcxx-debug`, and `make test PRESET=clang-22-libcxx-debug`.
- [ ] Record findings in `todo/07-alpha1-review/RESULT.md`.

## Acceptance criteria

- [ ] `RESULT.md` lists checked contracts, commands, findings, and changed files.
- [ ] Every blocking finding is fixed and covered by a focused regression test.
- [ ] No unrelated refactor or later-phase feature is introduced.
- [ ] Build, tests, and lint pass after corrections, or an exact environment limitation is recorded.

## Dependencies

- Depends on: Task 06.
- Blocks: Alpha 2 implementation (a future task).

## Deliverable

Review report plus only the minimal fixes required to make Alpha 1 satisfy its documented contract.
