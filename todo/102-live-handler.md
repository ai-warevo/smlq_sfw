# 102 — brain: the reply appears while it is written

**Status: decided, not implemented.**

## Why

The edit command of task 101 is not yet used. [MVP Live replies](mvp_live_replies.md) § Provisional edits makes the
handler publish the provisional message once the reply's text reaches 40 characters and ends on a sentence boundary,
edit it at most every 1.5 s, and leave the validated reply as the only final content.

## Acceptance Criteria

1. `LlmHandler` reads the `reply` string out of the stream as it arrives (escape-aware, the first key of the
   constrained object), publishes `SendMessageCommand` as the provisional message once the text reaches 40 characters
   and ends on a sentence boundary, and then edits it at most every 1.5 s through `EditMessageCommand`.
2. The final edit carries the validated reply as the reply style renders it (typos included, task 082); the streamed
   text is never what is finally displayed.
3. A failed validation edits the provisional message to the fixed fallback text and counts the delivery as a failure;
   a cancelled stream leaves the last sentence-complete text and stops editing.
4. No partial chunk ever becomes its own message, and no edit is published before the provisional message exists
   (the send is awaited through the bus, not through a sleep).
5. `brain.stream_edits` (true) disables the provisional edits in one flag: the reply is then sent once, as today; the
   `brain` section already exists from task 082, so this adds one key by the documented procedure.
6. `reply_stream_failures_total` counts the fallback cases (task 100 series) and the log names the `trace_id`, never
   the partial text.
7. `RULE-CONTENT-09` moves from `planned (Live replies)` to `implemented` in `scripts/gen_domain_rules.py` with its
   owner and pinned cases tagged `[RULE-CONTENT-09]`; `docs/DOMAIN_RULES.md` is regenerated.
8. `lib/domains/brain/tests/test_llm.cpp` pins: the 40-character and sentence-boundary gate, the 1.5 s cadence on an
   injected clock, one provisional message, the final edit, the fallback after a failed validation, the cancellation
   path and the disabled setting sending once.
9. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
10. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
11. One commit: `feat(brain): the reply appears while it is written`.
12. The same commit closes the phase: delete `todo/mvp_live_replies.md` and move its row in
    [ROADMAP](../docs/ROADMAP.md) from Planned to Delivered with the one-line summary.

## Files

1. `lib/domains/brain/src/handlers/llm_handler.{hpp,cpp}`.
2. `lib/core/include/core/config/brain.hpp`, `lib/core/src/config/brain.cpp`, `config.json.example`,
   `lib/core/tests/config_test.cpp`.
3. `scripts/gen_domain_rules.py`, `docs/DOMAIN_RULES.md`, `docs/ARCHITECTURE.md`, `docs/CONFIGURATION.md`,
   `docs/ROADMAP.md`, `todo/mvp_live_replies.md` (deleted).

## Dependencies

- After 101.

## Out of scope

- Editing after the stream ends (a correction turn): the final edit is final.
- Streaming the tool loop's rounds as edits: only the reply's own text is provisional.
