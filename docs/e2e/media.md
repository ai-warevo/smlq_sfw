# Media scenarios

What a voice note and an image become: the words the model is answered from, the text the store keeps beside the
message, and the provenance the prompt renders them with. Every case is a `drive=graph` run of the production
`brain::TurnPipeline`: an in-process event drives one turn, the real prompt builder and engines run over the injected
collaborators, and the channel's read side, the speech and vision clients and the `ILLMClient` are scripted.

**Sources:** [DOMAIN_RULES § Chat](../DOMAIN_RULES.md#chat--which-inbound-messages-are-answered), [LLM](../LLM.md),
[MEMORY § Prompt](../MEMORY.md#prompt), [EVENT_FLOW § A message, end to end](../EVENT_FLOW.md#a-message-end-to-end).

Fixed ids: the chat is `77`, the message `5`, the sender `11`, and Telegram's handle of the file `7001`. A media
message carries no text — its words are what the turn asks the client for — and every case is a reply turn with
`facts.enabled=false`.

### E2E-MEDIA-01 — A photo, a sticker and a video note are answered from their description, behind their provenance
- **Tag:** [auto-e2e] · drive=graph · source: RULE-CHAT-14, RULE-MEMORY-05,
  [MEMORY § Prompt](../MEMORY.md#prompt), [LLM § Seeing: the describer](../LLM.md#seeing-the-describer)
- **Setup:** the channel's read side answers each image's bytes for `download_media` — a JPEG for the photo, the video
  note and the thumbnail that stands for a moving sticker, a WebP for a still sticker; a scripted `IImageDescriber`
  answers `на фото собака на диване`; the scripted `ILLMClient` records every request and answers `model says hi`.
- **Action:** the husband sends one 2 KiB image with no text — a photo, a still sticker, a moving sticker by its
  thumbnail and a video note, each its own turn.
- **Assert:**
  - action: each turn asks `download_media` once, by handle `7001`, and the describer once, with the mime read from the
    bytes — `image/jpeg` or `image/webp` — and never from the kind; the transcriber is never asked
  - reply: each turn's completion request ends with the `user` message `[photo] на фото собака на диване`,
    `[sticker] на фото собака на диване` and `[video note] на фото собака на диване`, and one outbound message is sent
  - action: exactly one `MediaTextEvent` per turn, carrying the description as its text and the kind `image`, `sticker`
    and `video_note`; the mood proposal is never asked
  - log: one `Debug` line `brain: image described` per turn; no line at any level carries the description, the bytes
    or the handle
