# MVP Live replies

## Goal

The bot's reply appears while it is being written: one provisional message grows by in-place edits on sentence boundaries, and the final edit is the validated reply. A long generation stops feeling like silence.

## Scope

- A streaming completion transport with deadlines that survive a slow model.
- One provisional message, edited in place.
- The validated reply as the only final content.

## Modules

### Streaming transport

- `lib/infra/llm` gains server-sent-event reading in its transport (the model server module; the shared worker stays in `lib/infra/http`): first chunk within 30 s, 20 s of silence is a timeout, 120 s total, cancellation checked between chunks and a bounded accumulated body.
- `ILLMClient` gains a streaming generation whose final value is still the validated `{reply, actions/tool_calls}` object; the existing validator runs on the end of the stream, and the streamed text is never trusted as the reply.

### Provisional edits

- The handler extracts the `reply` string from the stream as it arrives (escape-aware, the first key of the constrained object), publishes the provisional message once the text reaches 40 characters and ends on a sentence boundary, and edits it at most every 1.5 s.
- `EditMessageCommand{trace_id, chat_id, text}` in `core/events/messaging.hpp`; the channel resolves the provisional message by the trace id of the send it extends, applies `telegram.edit_rate` (burst 1, refill 1/1.5 per s) plus the global ceiling and the 429 pause, and reports a refused edit with one `Warn` and no retry.
- The final edit carries the validated reply as the personality phase renders it (typos included). A failed validation edits the provisional message to the fixed fallback text and counts the delivery as a failure; a cancelled stream leaves the last sentence-complete text.
- `brain.stream_edits` (true) disables the provisional edits; the reply is then sent once, as today.

## Observability

- Add `llm_first_token_seconds`, `reply_edits_total{status}` and `reply_stream_failures_total`.
- Add `LLM_STREAM_TIMEOUT` and `EDIT_FAILED`.
- Never log partial reply text.

## Technical Decisions

1. One provisional message, never one message per chunk: a streamed reply is one message whose text grows.
2. Provisional text ends on a sentence boundary, so a crash or a cancellation leaves a complete sentence rather than a fragment.
3. Edits are budgeted like sends — their own per-chat bucket, the global ceiling and the server's flood pause — because Telegram limits edits too.
4. Only the `reply` field is read from the stream; tool calls and actions are acted on after validation, as in the non-streaming path.

## Target Modules & Interfaces

- **LLM**: the streaming generation on `ILLMClient`, SSE reading in the transport.
- **Events**: `EditMessageCommand`.
- **Channel**: `editMessageText` dispatch, the provisional-trace lookup, the edit bucket.
- **Config**: `brain.stream_edits` (true), `telegram.edit_rate`.
- **Metrics/tests**: SSE parsing (fragments, comments, `[DONE]`, split UTF-8), sentence boundary, edit cadence, final edit after a failed validation, cancellation.

## Success Criteria

- [ ] A long reply appears while it is written, as one message edited in place.
- [ ] No partial chunk becomes its own message.
- [ ] A stream failure still ends with a complete reply or the fallback text.
- [ ] Edits respect the per-chat budget and the global ceiling.
