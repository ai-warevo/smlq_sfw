# 108 — brain,channel_tg: record_audio sends a voice note

**Status: decided, not implemented.**

## Why

Synthesis is invisible until a tool asks for it and the channel sends it as a voice note, not a document.
[MVP Voice](mvp_voice.md) § Delivery, with the same explicit-media authorisation as photos.

## Acceptance Criteria

1. `record_audio` is a tool in the registry of task 093: it validates the request, calls `ITTSClient`, and publishes
   the channel's media command with the voice-note kind — the file is sent as a voice note, never as a document.
2. The channel's media command of task 104 gains the voice-note kind (`sendVoice`), with its own `RequestKind`, the
   same upload path and the same size cap; the conversation store records the sent note through the existing
   `MessageSentEvent`.
3. Explicit audio is authorised by the sender's identity from the message, exactly like photos: a contact's request
   and a proactive intent are refused with the rule named, and the refusal is a tool result, never a chat message.
4. A TTS failure, a cache failure or an over-long text is an error result for the model and never blocks a text
   reply; the `voice.enabled` false path never registers the tool, so the model cannot ask for it.
5. `RULE-CONTENT-08` gains the audio case and its pin in `scripts/gen_domain_rules.py` (the row is implemented from
   task 105); `docs/DOMAIN_RULES.md` is regenerated.
6. `lib/domains/brain/tests/test_tools.cpp` pins: a request synthesizes and delivers, a contact's and a proactive
   request are refused with the rule, an over-long text is refused before synthesis, and a synthesis failure is an
   error result with no message.
7. The synthesized text never reaches a log at info level; the engine, the cache hit and the `trace_id` may be logged.
8. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
9. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
10. One commit: `feat(brain,channel_tg): record_audio sends a voice note`.
11. The same commit closes the phase: delete `todo/mvp_voice.md` and move its row in [ROADMAP](../docs/ROADMAP.md)
    from Planned to Delivered with the one-line summary.

## Files

1. `lib/domains/brain/src/tools/` (the `record_audio` tool), `brain/src/orchestrator/orchestrator.cpp`.
2. `lib/domains/channel_tg/src/channel/` (the voice send), `src/requests/request_tracker.hpp`.
3. `lib/domains/brain/tests/test_tools.cpp`, `lib/domains/channel_tg/tests/`.
4. `scripts/gen_domain_rules.py`, `docs/DOMAIN_RULES.md`, `docs/ROADMAP.md`, `todo/mvp_voice.md` (deleted).

## Dependencies

- After 107.

## Out of scope

- Streaming audio while it is synthesized: one file per request.
- Selecting a voice per request: the configured engine is the voice.
