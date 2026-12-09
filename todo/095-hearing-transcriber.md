# 095 — http,speech: a transcriber over the shared transport

**Status: decided, not implemented.**

## Why

The second HTTP service is what makes the transport worth extracting. [MVP Hearing](mvp_hearing.md) § Transcription
puts the HTTP transport and worker into `lib/infra/http`, then builds the audio module on it: a multipart POST to
`<media.transcription.endpoint>/v1/audio/transcriptions`, a bounded deadline and a content-keyed cache, behind a
`core` query.

## Acceptance Criteria

1. `http_transport`/`http_worker` move from `lib/infra/llm` into a new `lib/infra/http` module with its own
   `CMakeLists.txt`; `lib/infra/llm` links it, `DEPS`/`PRIVATE_DEPS` stay as they were, and every later client
   (`speech`, `comfy`, `web`) links `infra/http` instead of reaching into `infra/llm`.
2. `lib/core/include/core/media/imedia.hpp` declares `ITranscriber::transcribe(AudioRequest)` with
   `AudioRequest{bytes, mime, language}` and `Transcript{text, language}`; no HTTP type leaves the adapter.
3. `lib/infra/speech` implements the transcriber against `<media.transcription.endpoint>/v1/audio/transcriptions`
   with the configured model, a 20 s deadline and at most one retry; the multipart request carries the bytes, the
   mime and the model, and the response's text is parsed, never logged.
4. Results are cached by the SHA-256 of the bytes plus the model: 1,000 entries and 64 MiB, oldest evicted first,
   separate from Seeing's image cache; a cache miss is one request, a hit is none.
5. `transcription_requests_total{status}` and `transcription_latency_seconds` are served on `/metrics`;
   `MEDIA_TOO_LARGE`, `MEDIA_DOWNLOAD_FAIL` and `TRANSCRIPTION_FAIL` exist in `core/error.hpp`/`error.cpp`;
   `media.transcription.model` arrives by the documented config procedure.
6. `lib/infra/speech/tests/` pins the multipart request shape, the deadline and single retry, the cache identity, a
   failed transcription and no transcript in any log line; a scripted transport stands in for the socket.
7. `docs/DEPENDENCIES.md` and `docs/ARCHITECTURE.md` § Domain Boundaries name `infra/http` and `infra/speech`;
   [DOCKER](../docs/DOCKER.md) changes only if the phase adds a service (it does not: the endpoint is configured).
8. `make test PRESET=gcc-15-debug` passes (the build moved); `make asan && make tsan` passes (the worker threads).
9. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
10. One commit: `feat(http,speech): a transcriber over the shared transport`, deleting this task file.

## Files

1. `lib/infra/http/` (the moved transport and worker, its `CMakeLists.txt`), `lib/infra/llm/CMakeLists.txt`.
2. `lib/core/include/core/media/imedia.hpp`.
3. `lib/infra/speech/` — the adapter, the cache and their `CMakeLists.txt`.
4. `lib/core/include/core/config/media.hpp`, `lib/core/src/config/media.cpp`, `config.json.example`,
   `lib/core/tests/config_test.cpp`.
5. `lib/core/include/core/error.hpp`, `lib/core/src/error.cpp`; `lib/core/include/core/telemetry/itelemetry.hpp`,
   `lib/infra/telemetry/src/metrics.cpp`.
6. `lib/infra/speech/tests/`, `docs/DEPENDENCIES.md`, `docs/ARCHITECTURE.md`, `docs/CONFIGURATION.md`.

## Dependencies

- After 094.

## Out of scope

- The transcript in the prompt and the handler call — task 096.
- Voice synthesis (Piper) and the shared `speech` module's TTS half: the Voice phase.
