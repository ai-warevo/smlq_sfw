# MVP Seeing

## Goal

The bot understands photos, stickers and video-note thumbnails: the husband sends an image and she answers with what it shows, instead of dropping the message as non-text.

## Scope

- Image attachments accepted by the channel with their metadata.
- A bounded description through the model server's vision projector.
- The description in the reply prompt, with its provenance.

## Modules

### Channel

- `MediaKind` gains `sticker` and `video_note`; `IncomingMessage.attachment` carries the same metadata as a voice note.
- The filter accepts a photo, a sticker or a video note from an admitted sender when vision is enabled and the file is under 20 MiB.
- `IChannelQueries::download_media` serves the bytes; a video note is represented by its thumbnail, not by extracted frames.

### Description

- `core/media/` gains `IImageDescriber::describe(ImageRequest)` — `ImageRequest{bytes, mime, prompt}`, `ImageDescription{text}`; implemented in `lib/infra/llm` — the model server module, the same server and projector — against the reply endpoint with an image content part (base64 data URI), a 30 s deadline and at most one retry.
- The deployed llama-server already loads the vision projector ([DOCKER § Profiles](../docs/DOCKER.md#profiles)); this phase adds the requester, not a service.
- Config: `media.vision_enabled` (true), `media.analyse_contacts` (false), `media.max_image_bytes` (20 MiB), `media.description_max_chars` (2,000).
- Descriptions are cached by the SHA-256 of the bytes plus the model and the describer prompt, 1,000 entries and 64 MiB, oldest evicted.

### Prompt

- The description enters the prompt as a typed field with a provenance line (`[photo]`, `[sticker]`, `[video note]`).
- The description is also stored beside its message and embedded (task 130, the same seam Hearing adds), so a photo or a sticker is recallable later instead of being described once and lost.
- `RULE-CHAT-14`: an image is described only from an admitted sender, only when vision is enabled, and only under the caps; a contact's image is dropped with one named reason unless `media.analyse_contacts` is set.

## Observability

- Add `media_received_total{kind,status}`, `vision_requests_total{status}` and `vision_latency_seconds`.
- Add `VISION_FAIL` and `MEDIA_UNSUPPORTED`.
- Never log the description or the bytes at info level.

## Technical Decisions

1. Vision reuses the reply server and its projector: one model server, no new container.
2. A video note is understood by its thumbnail; frame extraction needs a media dependency and a pipeline nobody asked for yet (`ponytail:` in the code, the ceiling recorded here).
3. Descriptions are content-keyed, never name-keyed: the same sticker anywhere is described once, and a renamed file is not a new cost.
4. Only the husband's images are described by default; a contact's image is a named drop, because describing every contact's picture is a cost with no user.

## Target Modules & Interfaces

- **Core**: `IImageDescriber`, `ImageRequest`, `ImageDescription`; `MediaKind` and `Attachment` extensions.
- **Channel**: the image branches of the inbound filter.
- **Brain**: the handler describes the image before building the prompt.
- **Config**: the `media` section above.
- **Metrics/tests**: per-kind acceptance, cap rejection, contact exclusion, request shape, cache identity.

## Success Criteria

- [ ] A photo is answered with what it shows.
- [ ] A sticker and a video-note thumbnail are described.
- [ ] A contact's image is not described unless explicitly enabled.
- [ ] Oversized images are refused before a download.
