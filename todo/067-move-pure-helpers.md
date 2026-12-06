# 067 — Move the pure helpers out of tg_channel.cpp

## Context

`tg_channel.cpp` opens with 190 lines of free functions that depend on nothing but their inputs: `TokenBucket` (classic bucket, injected time), `kMaxMessageTextLength` and `split_message_text` (Telegram's 4096 limit, cut on a code-point boundary in UTF-16 units), the `is_valid_tg_login_link` check, and — inline in `TgChannel::send()` — the two guards that reject an empty text and a command with attachments before anything else.

None of them needs the update stream, the bus, a logger, a clock of its own or a thread. Moving them out is a pure move that makes each testable on its own and shrinks the file the session class stays in.

## Scope

Extract to `lib/domains/channel_tg/src/`:
- `token_bucket.{hpp,cpp}` — `TokenBucket` verbatim (burst, refill, `try_acquire(now)` returning the wait until a token is free);
- `outbound_text.{hpp,cpp}` — `kMaxMessageTextLength` and `split_message_text`;
- `outbound_policy.{hpp,cpp}` — `enum class SendRejection { empty_text, attachments, not_authorized }` and `validate_outbound(const core::channel::OutgoingMessage&, bool authorized) -> std::optional<SendRejection>`, evaluated in the order `send()` evaluates today: empty text, attachments, authorization.

The channel keeps the log lines and the metric and chooses them by the enum. The policy must stay free of the logger, so the wording is not moved into it; a policy that logged would break the "no logger" rule of 061's catalog for pure units.

## Acceptance Criteria

- [ ] The three pairs exist under `src/`, each with a hand-written include guard in the existing `src/` form and a one-line responsibility comment.
- [ ] `tg_channel.cpp` no longer defines `TokenBucket`, `split_message_text`, `kMaxMessageTextLength` or the inline send guards; the log lines `sendMessage rejected … empty text` and `… attachment(s) — this build sends text only` are byte-identical to before the change.
- [ ] `validate_outbound` is free of TDLib, the bus, telemetry, any clock, filesystem, network and mutable global state; `TokenBucket` takes its time as a parameter.
- [ ] A new `tests/test_outbound_policy.cpp` pins RULE-CONTENT-01, 02 and 04 with unit cases: each rejection and its reason, the order of the three checks, `TokenBucket` burst/refill/wait arithmetic, the 4096 boundary and the astral cut, and each case is tagged with its rule ID.
- [ ] The 79 integration cases of 066 are unchanged and pass.
- [ ] `lib/domains/channel_tg/CMakeLists.txt` lists the new sources with the dependency boundaries intact.
- [ ] `make quick DOMAIN=channel_tg PRESET=clang-22-libcxx-debug` passes.
- [ ] `make gate PRESET=clang-22-libcxx-debug` passes.
- [ ] `CMakeLists.txt` and `.cpp` files under `lib/` changed: `make test PRESET=gcc-15-debug` passes.

## Dependencies

- After 066 (the unit tests cite the catalog and the rule tags exist).

## Deliverable

Three pure units under `src/`, the unit test file that pins their rules, and a smaller `tg_channel.cpp`.
