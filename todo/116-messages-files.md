# 116 — channel_tg: files upload and download inside the caps

**Status: decided, not implemented.**

## Why

The photo and voice paths each carry their own transfer; [MVP Messages](mvp_messages.md) § File transfer adds the
generic one, bounded at the channel: a large file is refused with a code rather than streamed into memory, and the
bytes never travel through Brain.

## Acceptance Criteria

1. A typed `UploadMediaCommand` and a typed download response exist in `core`; the channel executes them through
   `uploadFile`/`getFile`, and the file's bytes never become a bus payload or a Brain object.
2. Size and type caps are checked before the transfer starts, from the configured `media.max_file_bytes` and the
   operation's declared kind; an over-cap download is refused before it starts, never truncated after it.
3. The transfer is owner-command gated like every management operation (task 112's confirmation only where it is
   destructive, an audit row always), and an idempotency key makes a retried upload unable to send twice.
4. `media_transfer_bytes{direction}` (a counter of bytes with a bounded direction label) is served on `/metrics`;
   `MEDIA_TRANSFER_FAIL` exists in `core/error.hpp`/`error.cpp`; file paths and bytes never reach a log.
5. `lib/domains/channel_tg/tests/` pins: an upload and a download round trip through the fake client, an over-cap file
   refused before the request, a failed transfer reported once with no retry loop, and the idempotent replay.
6. `docs/ARCHITECTURE.md` § Event Flow and `docs/RUNTIME.md` name the transfer path and its caps.
7. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
8. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
9. One commit: `feat(channel_tg): files upload and download inside the caps`.
10. The same commit closes the phase: delete `todo/mvp_messages.md` and move its row in [ROADMAP](../docs/ROADMAP.md)
    from Planned to Delivered with the one-line summary.

## Files

1. `lib/core/include/core/events/messaging.hpp` (the upload command and the download response).
2. `lib/core/include/core/channel/management.hpp` (the transfer operations),
   `lib/domains/channel_tg/src/management/` (the implementation and tests),
   `src/requests/request_tracker.hpp`.
3. `lib/core/include/core/telemetry/itelemetry.hpp`, `lib/infra/telemetry/src/metrics.cpp`;
   `lib/core/include/core/error.hpp`, `lib/core/src/error.cpp`.
4. `docs/ARCHITECTURE.md`, `docs/RUNTIME.md`, `docs/ROADMAP.md`, `todo/mvp_messages.md` (deleted).

## Dependencies

- After 115.

## Out of scope

- Streamed transfers: one bounded read.
- The photo and voice commands already delivered: they keep their own kinds and caps.
