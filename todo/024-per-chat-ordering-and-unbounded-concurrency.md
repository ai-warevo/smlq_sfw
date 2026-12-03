# 024 — Replies are unordered within a chat and task count is unbounded

- **Priority:** Medium
- **Category:** Correctness / Concurrency

## Affected files & line numbers

- `lib/brain/src/orchestrator.cpp:27-42` — one detached `echo_task` per event.
- `lib/brain/src/orchestrator.cpp:67-73` — each task sleeps an independent random 1.5–3.0 s.
- `docs/PROJECT_CONTEXT.md:90` (decision 26) — "serialize work per `chat_id` and cap generation at 2 concurrent requests process-wide".

## Problem

Two messages A and B sent one second apart get independent delays, so the reply to B can be sent before the reply to A. Every incoming message allocates a coroutine frame holding a copy of the text for up to three seconds; nothing limits how many exist at once.

## Risk

Out-of-order answers look broken to the user; memory grows linearly with an input burst. With LLM calls in Alpha 2 the same structure would start unlimited concurrent generations.

## Acceptance Criteria

- [ ] Work for one `chat_id` is processed strictly in arrival order (per-chat queue or strand).
- [ ] A process-wide cap on concurrent tasks exists, with a bounded backlog per chat; overflow is logged at `Warn` with the dropped message's `trace_id`.
- [ ] Test: three events for one chat published in order A, B, C produce `SendMessageCommand`s in the order A, B, C regardless of delays (fake delay source).
- [ ] Test: events for two different chats are processed concurrently.
