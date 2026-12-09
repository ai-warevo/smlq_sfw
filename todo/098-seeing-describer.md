# 098 — llm: the vision projector describes an image

**Status: decided, not implemented.**

## Why

The accepted image of task 097 is still only bytes. [MVP Seeing](mvp_seeing.md) § Description puts the describer in
`core/media` and its implementation in `lib/infra/llm`: the reply server already loads the vision projector, so this
phase adds the requester, not a service — one model server, no new container.

## Acceptance Criteria

1. `lib/core/include/core/media/imedia.hpp` gains `IImageDescriber::describe(ImageRequest)` with
   `ImageRequest{bytes, mime, prompt}` and `ImageDescription{text}`; no HTTP or base64 type leaves the adapter.
2. `lib/infra/llm` implements it against the reply endpoint with an image content part (base64 data URI, the
   configured model) and a bounded describer prompt, a 30 s deadline and at most one retry.
3. The description is bounded by `media.description_max_chars` (2,000) at the adapter, which is the last place it can
   be; an over-long model answer is truncated at a code-point boundary, never cut mid-character.
4. Descriptions are cached by the SHA-256 of the bytes plus the model and the describer prompt — 1,000 entries and
   64 MiB, oldest evicted — a separate store from Hearing's transcript cache; the same sticker anywhere is described
   once.
5. `vision_requests_total{status}` and `vision_latency_seconds` are served on `/metrics`; `VISION_FAIL` and
   `MEDIA_UNSUPPORTED` exist in `core/error.hpp`/`error.cpp`; `media.description_max_chars` and the describer model
   arrive by the documented config procedure (the describer model defaults to `llm.model`).
6. The description, the bytes and any file path never reach a log at any level or a metric label.
7. `lib/infra/llm/tests/` pins the request's image part, the deadline and retry, the cache identity, a failed call
   and the character-boundary truncation, through the scripted transport.
8. [DOCKER](../docs/DOCKER.md) records that the vision projector is already loaded by the reply server and that this
   phase adds no service.
9. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
10. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
11. One commit: `feat(llm): the vision projector describes an image`, deleting this task file.

## Files

1. `lib/core/include/core/media/imedia.hpp`.
2. `lib/infra/llm/include/llm/`, `lib/infra/llm/src/` — the describer and its cache.
3. `lib/core/include/core/config/media.hpp`, `lib/core/src/config/media.cpp`, `config.json.example`,
   `lib/core/tests/config_test.cpp`.
4. `lib/core/include/core/error.hpp`, `lib/core/src/error.cpp`; `lib/core/include/core/telemetry/itelemetry.hpp`,
   `lib/infra/telemetry/src/metrics.cpp`.
5. `lib/infra/llm/tests/`, `docs/DOCKER.md`, `docs/CONFIGURATION.md`.

## Dependencies

- After 097.

## Out of scope

- The description in the prompt and the handler call — task 099.
- Frame extraction from a video note: the thumbnail is the ceiling, marked `ponytail:` in the code.
