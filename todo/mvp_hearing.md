# MVP Hearing

## Goal

The bot understands voice notes: a spoken message from the husband is transcribed and answered as if it were typed.

## Scope

- Voice notes accepted by the channel with their metadata.
- A bounded download and a transcription client.
- The transcript in the reply prompt, with its provenance.

## Modules

### Channel

- `IncomingMessage` gains an optional `Attachment`; `Attachment` gains `file_id`, `unique_id`, `size_bytes` and `duration_seconds`; `MediaKind::voice` already exists.
- The inbound filter accepts a voice note only from an admitted sender, only when a transcriber is configured, and only under the caps: 20 MiB per file and 5 minutes per note.
- `IChannelQueries::download_media(file_id)` returns the bytes, bounded by the same cap; TDLib stays inside the channel.

### Transcription

- `core/media/` with `ITranscriber::transcribe(AudioRequest)` — `AudioRequest{bytes, mime, language}`, `Transcript{text, language}`; implemented in a new `lib/infra/speech/` module (the audio services: transcription here, synthesis in [Voice](mvp_voice.md)) as a multipart `POST` to `<media.transcription.endpoint>/v1/audio/transcriptions` with the configured model, a 20 s deadline and at most one retry. `infra/speech` links `lib/infra/http/`, the shared transport and worker this phase promotes out of `infra/llm`.
- Config: `media.transcription.endpoint` (empty means the feature is off), `media.transcription.model`, `media.max_file_bytes` (20 MiB), `media.voice_max_seconds` (300).
- Results are cached by the SHA-256 of the bytes plus the model, 1,000 entries and 64 MiB, oldest evicted; the image cache of [Seeing](mvp_seeing.md) is a separate store.

### Prompt

- The transcript enters the prompt as a typed field with a provenance line (`[voice note 42 s]`), never as a string tag — there is no markup protocol to escape.
- The transcript is also stored beside its message and embedded (task 130), so a voice note is recallable months later instead of being answered once and lost.
- `RULE-CHAT-13`: a voice note is answered only from an admitted sender, only with a configured transcriber, and only under the caps; anything else is dropped with one named reason and counted `filtered`.

## Observability

- Add `media_received_total{kind,status}`, `transcription_requests_total{status}` and `transcription_latency_seconds`.
- Add `MEDIA_TOO_LARGE`, `MEDIA_DOWNLOAD_FAIL` and `TRANSCRIPTION_FAIL`.
- Never log the transcript, the audio bytes or a file path at info level.

## Technical Decisions

1. The transcriber is an HTTP adapter behind a `core` query, not a TDLib feature: it is testable with the WireMock double and replaceable without touching the channel.
2. Telegram's own recognition is not used: it requires a Premium account and its result is an update that can wait without a deadline.
3. An unavailable transcriber is a named drop, not an apology message — the feature is off until an endpoint is configured.
4. The transport and worker move to `lib/infra/http` with this phase: the first second service module is what makes the shared piece worth extracting, and every later client (`speech`, `comfy`, `web`) links it instead of `infra/llm`.

## Target Modules & Interfaces

- **Core**: `core/media/imedia.hpp`, `ITranscriber`, `AudioRequest`, `Transcript`; `IChannelQueries::download_media`.
- **Channel**: the voice branch of the inbound filter.
- **Brain**: the handler asks the transcriber before building the prompt.
- **Config**: the `media` section above.
- **Metrics/tests**: cap rejection, configured/unconfigured path, multipart request shape, cache identity, no content in logs.

## Success Criteria

- [ ] A voice note is answered as if it were typed.
- [ ] Without a configured transcriber the note is dropped with a named reason.
- [ ] Oversized and overlong notes are refused before a download.
- [ ] The transcript never reaches a log or a metric label.
