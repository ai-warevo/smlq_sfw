# 021 — Outgoing text is not validated against Telegram limits

- **Priority:** Medium
- **Category:** Correctness / Input validation

## Affected files & line numbers

- `lib/brain/src/orchestrator.cpp:79` — `fmt::format("Echo: {}", evt.message.text)` adds six characters to a message that may already be at the limit.
- `lib/channel_tg/src/tg_channel.cpp:137-143` — `send()` passes `message.text` to `inputMessageText` unchecked.
- `lib/core/include/core/channel/message.hpp:34-39` — `OutgoingMessage` carries no invariant.
- `lib/core/include/core/error.hpp:34` — `echo_empty_message` is defined and unused.

## Problem

Telegram rejects text messages that are empty or longer than 4096 UTF-8 characters. Echoing a 4091–4096 character message therefore always fails; the failure surfaces only as a generic "TDLib error req=N" line without `trace_id` (task 022), after the typing indicator was already shown. `OutgoingMessage::attachments` is accepted and ignored. The empty-text guard lives only in the channel's receive path (`tg_channel.cpp:439-442`), not at the send boundary that later Brain features will use.

## Risk

Silently missing replies for long inputs; the same gap will swallow LLM replies in Alpha 2.

## Acceptance Criteria

- [ ] `send()` rejects empty text and logs `Error` with `trace_id` and a `core::ErrorCode`; text longer than 4096 code points is split into consecutive messages on a UTF-8 boundary (or rejected, if the design prefers — one behaviour, documented).
- [ ] Non-empty `attachments` are either sent or rejected with an error; never ignored silently.
- [ ] Unit tests cover: empty text, exactly 4096 code points, 4097 code points, and multi-byte text whose split point falls inside a code point.
- [ ] The echo reply for a 4096-character input is delivered completely.
