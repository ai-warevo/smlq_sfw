# 097 — channel_tg: photos, stickers and video notes are accepted

**Status: decided, not implemented.**

## Why

The husband sends a picture and gets silence, because only text is answered. [MVP Seeing](mvp_seeing.md) § Channel
accepts a photo, a sticker or a video-note thumbnail under the same caps as a voice note, describes only the
husband's by default, and names every refusal.

## Acceptance Criteria

1. `MediaKind` gains `sticker` and `video_note` (the enum already carries `photo`), `IncomingMessage.attachment`
   carries the same metadata as a voice note, and a video note is represented by its thumbnail — no frame extraction.
2. The filter accepts a photo, sticker or video-note thumbnail only when the sender is admitted, vision is enabled,
   and the file is at most `media.max_image_bytes` (20 MiB); a contact's image is dropped with a named reason unless
   `media.analyse_contacts` is set.
3. The new `media` keys (`vision_enabled` true, `analyse_contacts` false, `max_image_bytes`) arrive by the procedure in
   [CONFIGURATION § Adding a setting](../docs/CONFIGURATION.md) and are read by the filter, not by the describer.
4. `media_received_total{kind,status}` counts each accepted or refused image by kind and status; nothing logs the
   bytes, the file id or the path at info level.
5. `RULE-CHAT-14` moves from `planned (Seeing)` to `implemented` in `scripts/gen_domain_rules.py` with its owner and
   pinned cases tagged `[RULE-CHAT-14]`; `RULE-CHAT-06`'s row text gains the admitted-image exception in the same
   commit and its existing cases stay green; `docs/DOMAIN_RULES.md` is regenerated.
6. `lib/domains/channel_tg/tests/` pins: each of the three kinds accepted from the husband, a contact's image dropped
   unless enabled, an oversized image refused before a download, and an unknown media kind still carried as
   `unknown` and dropped.
7. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
8. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
9. One commit: `feat(channel_tg): photos, stickers and video notes are accepted`, deleting this task file.

## Files

1. `lib/core/include/core/channel/message.hpp`.
2. `lib/domains/channel_tg/src/inbound/inbound_policy.{hpp,cpp}`, `src/channel/tg_channel_traffic.cpp`.
3. `lib/core/include/core/config/media.hpp`, `lib/core/src/config/media.cpp`, `config.json.example`,
   `lib/core/tests/config_test.cpp`.
4. `lib/core/include/core/telemetry/itelemetry.hpp`, `lib/infra/telemetry/src/metrics.cpp`.
5. `scripts/gen_domain_rules.py`, `docs/DOMAIN_RULES.md`, `docs/CONFIGURATION.md`.

## Dependencies

- After 096m (the last E2E harness task).

## Out of scope

- Description, cache and the prompt — tasks 098 and 099.
- Full video-frame analysis: a `ponytail:` note in the code names the thumbnail's ceiling and the upgrade path.
