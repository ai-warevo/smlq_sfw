# 104 — core,channel_tg: a photo is uploaded and sent as a photo

**Status: decided, not implemented.**

## Why

The channel rejects a command carrying an attachment today, so a generated file has no way to the chat.
[MVP Photos](mvp_photos.md) § Modules gives the channel one typed media command: it uploads the file and sends it as
a photo, bounded, with no bytes in the logs — and it stays the only component that talks to TDLib.

## Acceptance Criteria

1. A typed media command (`SendPhotoCommand{trace_id, chat_id, path, caption?}` in
   `lib/core/include/core/events/messaging.hpp`, `TraceId` first) is declared; the channel is its one executor, and
   `SendMessageCommand`'s existing attachment rule is unchanged.
2. The channel uploads the file (`uploadFile`) and sends it as a photo (`sendPhoto`), both through the existing
   request table with their own `RequestKind` entries; the send reports its outcome through the same
   `MessageSentEvent` path as a text reply, so the conversation store sees it.
3. The file is validated before the upload: it exists, is a regular file, is at most the configured cap, and is a
   path the channel is given — the channel never concatenates user input into a path; a refusal is one `Error` naming
   the reason, never a partial send.
4. The file's bytes, its path and the caption never reach a log at info level; the `trace_id` and the size may be
   logged; a failed upload is one `Error` with a stable code and no retry loop.
5. `generated_media_bytes{kind}` counts what left the process (shared with the Voice phase's kind label); the new
   `RequestKind` entries are wired into the receive loop's dispatch by kind, never by the result's type.
6. `lib/domains/channel_tg/tests/` pins: a valid command uploads and sends, an oversized or missing file is refused
   before the upload, an upload failure reports and never retries, and the send outcome is published.
7. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
8. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
9. One commit: `feat(core,channel_tg): a photo is uploaded and sent as a photo`, deleting this task file.

## Files

1. `lib/core/include/core/events/messaging.hpp`.
2. `lib/domains/channel_tg/src/channel/` (upload and send), `src/requests/request_tracker.hpp`,
   `src/outbound/` (the command's validation).
3. `lib/core/include/core/telemetry/itelemetry.hpp`, `lib/infra/telemetry/src/metrics.cpp`.
4. `lib/domains/channel_tg/tests/`, `docs/ARCHITECTURE.md`.

## Dependencies

- After 103.

## Out of scope

- Generation, prompt engineering and the acceptance check — task 105.
- A generic file transfer with document kinds: the Messages phase adds it.
