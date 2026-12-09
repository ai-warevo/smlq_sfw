# 106 — speech: Piper speaks over Wyoming, and Opus is encoded in process

**Status: decided, not implemented.**

## Why

[MVP Voice](mvp_voice.md) § Piper client calls the voice service the Compose graph already pins — Wyoming over
`tcp://tts:10200`, not an HTTP endpoint the container does not serve — and encodes OGG/Opus in process, so the
release binary needs no external encoder and the container stays a data directory.

## Acceptance Criteria

1. `core/` declares `ITTSClient`, `SpeechRequest{text, voice, speed}` and `SpeechResponse{audio, container}`; the
   adapter lives in `lib/infra/speech/` next to the transcriber, so the engine can be replaced without touching
   Brain.
2. The Wyoming client speaks the request header and `audio-chunk` frames over `tcp://tts:10200`, reads the raw mono
   PCM at the container's sample rate, and validates text (non-empty, bounded), voice and speed 0.5–2.0 before a
   connection is opened.
3. The PCM is encoded to OGG/Opus in process with libopus and libogg (added to `conan/conanfile.py`, the lock
   refreshed with `make local-lock PRESET=gcc-15-debug`, the license recorded in
   [DEPENDENCIES](../docs/DEPENDENCIES.md)), and the encoded container is validated before it leaves the adapter.
4. The `voice` section (`enabled`, `engine`, `max_chars`) arrives by the procedure in
   [CONFIGURATION § Adding a setting](../docs/CONFIGURATION.md); `enabled` false means no tool is registered.
5. `tts_requests_total{status}` and `tts_latency_seconds` are served on `/metrics`;
   `TTS_SYNTHESIS_FAIL` exists in `core/error.hpp`/`error.cpp`; the synthesized text is never logged at info level.
6. The `tts` profile becomes a called service: `docker/profiles/tts.yml` declares the bot's `depends_on` for it,
   `scripts/compose.py` and the run targets select it, and `make ci-docker-check` passes for every combination.
7. `lib/infra/speech/tests/` pins the protocol frames, the speed bounds, a valid container's magic bytes, a refused
   request and a failed synthesis, against a scripted socket.
8. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes (the socket and its worker).
9. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
10. One commit: `feat(speech): Piper speaks over Wyoming, and Opus is encoded in process`, deleting this task file.

## Files

1. `lib/core/include/core/media/imedia.hpp` (the TTS types) or a sibling header in `core/`.
2. `lib/infra/speech/` (the Wyoming client and the encoder), its `CMakeLists.txt` and tests.
3. `conan/conanfile.py`, `conan/conan.lock`, `docs/DEPENDENCIES.md`.
4. `lib/core/include/core/config/voice.hpp`, `lib/core/src/config/voice.cpp`, the `Config` field,
   `config.json.example`, `lib/core/tests/config_test.cpp`.
5. `lib/core/include/core/error.hpp`, `lib/core/src/error.cpp`; `lib/core/include/core/telemetry/itelemetry.hpp`,
   `lib/infra/telemetry/src/metrics.cpp`.
6. `docker/profiles/tts.yml`, `docker/compose.yml`, `scripts/compose.py`, `mk/local.mk`/`mk/prod.mk`,
   `docs/DOCKER.md`, `docs/CONFIGURATION.md`.

## Dependencies

- After 105.

## Out of scope

- The cache and the `record_audio` tool — tasks 107 and 108.
- An HTTP speech endpoint or a cloud voice: the client follows the service it calls.
