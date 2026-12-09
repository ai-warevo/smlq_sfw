# 107 — speech: synthesized audio is cached

**Status: decided, not implemented.**

## Why

The same sentence should not be synthesized twice, and a voice note can take seconds.
[MVP Voice](mvp_voice.md) § Cache keys the audio by what it is — normalized voice, speed, text and engine version —
and bounds the store, so the cache survives a restart without growing forever.

## Acceptance Criteria

1. The key is the SHA-256 of the normalized voice, speed, text and engine version; it never contains a `trace_id`, a
   chat id or a secret.
2. The cache holds at most 2,000 entries and 2 GiB, evicting oldest-first; a value over the remaining space is
   skipped rather than evicting everything for it; both bounds are configurable through
   `voice.cache_max_entries`/`voice.cache_max_bytes` by the documented procedure.
3. Writes go through a temporary file and an atomic rename, so a crash never leaves a half-written entry; a read
   validates the entry's container before returning it.
4. `tts_cache_hits_total` and `tts_cache_bytes` are served on `/metrics`; `TTS_CACHE_ERROR` exists in
   `core/error.hpp`/`error.cpp`.
5. A cache write or read failure is one `Warn` and an uncached send, never a failed reply and never a retry loop
   ([MVP Voice](mvp_voice.md) § Technical Decisions 5).
6. `lib/infra/speech/tests/` pins: the key is stable across runs and different for a different engine version, the
   entry/byte bounds evict oldest-first, a crash-simulated temp file is ignored, an invalid container is a miss, and
   the cache survives a restart (a second client on the same directory hits).
7. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
8. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
9. One commit: `feat(speech): synthesized audio is cached`, deleting this task file.

## Files

1. `lib/infra/speech/src/` (the cache), `lib/infra/speech/CMakeLists.txt`, `lib/infra/speech/tests/`.
2. `lib/core/include/core/config/voice.hpp`, `lib/core/src/config/voice.cpp`, `config.json.example`,
   `lib/core/tests/config_test.cpp`.
3. `lib/core/include/core/error.hpp`, `lib/core/src/error.cpp`; `lib/core/include/core/telemetry/itelemetry.hpp`,
   `lib/infra/telemetry/src/metrics.cpp`.
4. `docs/CONFIGURATION.md`, `docs/ARCHITECTURE.md` § Observability.

## Dependencies

- After 106.

## Out of scope

- The `record_audio` tool and the delivery — task 108.
- A shared cache with photos or transcripts: each content store is its own.
