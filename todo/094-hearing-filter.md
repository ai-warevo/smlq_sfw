# 094 — core,channel_tg: a voice note is accepted only under the caps

**Status: decided, not implemented.**

## Why

The channel drops every non-text message today, so a voice note never reaches Brain. [MVP Hearing](mvp_hearing.md)
§ Channel lets a voice note in, but only from an admitted sender, only when a transcriber is configured, and only
under the caps — a named drop and a counted `filtered`, never an apology to the chat.

## Acceptance Criteria

1. `Attachment` in `lib/core/include/core/channel/message.hpp` gains `file_id`, `unique_id`, `size_bytes` and
   `duration_seconds` (the kind and data fields already exist), and `IncomingMessage` gains an optional attachment;
   `MediaKind::voice` is the kind this phase accepts.
2. The inbound filter accepts a voice note only when the sender is admitted, `media.transcription.endpoint` is
   non-empty, the file is at most `media.max_file_bytes` (20 MiB) and the note is at most `media.voice_max_seconds`
   (300 s); every refusal is one distinct `DropReason` and one `filtered` count, and the check happens before any
   download.
3. `IChannelQueries::download_media(file_id)` (the seam of task 092) returns the bytes bounded by the same cap; no
   document id, path or bytes are logged at info level.
4. `media_received_total{kind,status}` is served on `/metrics` with enum labels; the new `media` config section
   (`transcription.endpoint`, `max_file_bytes`, `voice_max_seconds`) arrives by the procedure in
   [CONFIGURATION § Adding a setting](../docs/CONFIGURATION.md), and an empty endpoint is the documented "feature
   off".
5. `RULE-CHAT-13` moves from `planned (Hearing)` to `implemented` in `scripts/gen_domain_rules.py` with its owner and
   a pinned case tagged `[RULE-CHAT-13]`; `RULE-CHAT-06`'s row text gains the admitted-voice-note exception in the
   same commit and its existing cases stay green; `docs/DOMAIN_RULES.md` is regenerated.
6. `lib/domains/channel_tg/tests/` pins: an admitted voice note is accepted, a contact's is not, an unconfigured
   endpoint is a named drop, and an oversized or overlong note is refused before a download.
7. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
8. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
9. One commit: `feat(core,channel_tg): a voice note is accepted only under the caps`, deleting this task file.

## Files

1. `lib/core/include/core/channel/message.hpp`.
2. `lib/domains/channel_tg/src/inbound/inbound_policy.{hpp,cpp}`, `src/inbound/roster.*` if admission needs a helper,
   `src/channel/tg_channel_traffic.cpp` (the TDLib shape of a voice message).
3. `lib/core/include/core/config/media.hpp`, `lib/core/src/config/media.cpp`, the `Config` field,
   `config.json.example`, `lib/core/tests/config_test.cpp`.
4. `lib/core/include/core/telemetry/itelemetry.hpp`, `lib/infra/telemetry/src/metrics.cpp`.
5. `scripts/gen_domain_rules.py`, `docs/DOMAIN_RULES.md`, `docs/CONFIGURATION.md`, `docs/ARCHITECTURE.md`,
   `docs/RUNTIME.md`.

## Dependencies

- After 093 (the query seam).

## Out of scope

- Transcription and the prompt — tasks 095 and 096.
- Any other media kind: photos, stickers and video notes are task 097.
