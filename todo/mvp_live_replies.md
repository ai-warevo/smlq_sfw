# MVP Live replies

## Goal

The bot's reply appears while it is being written: the streamed text is cut at natural sentence and paragraph
boundaries and each piece is sent as its own chat message, with a typing indicator and a natural pause before the
next. A long generation stops feeling like silence, and the conversation reads like a person sending a few messages
rather than a bot that edits one.

## Scope

- A streaming completion transport with deadlines that survive a slow model.
- Sentence and paragraph chunking of the reply, published as consecutive messages.
- Realistic pacing — typing action and a pause per chunk — with no message ever edited.

## Modules

### Streaming transport

- `lib/infra/llm` gains server-sent-event reading in its transport (the model server module; the shared worker stays in
  `lib/infra/http`): first chunk within 30 s, 20 s of silence is a timeout, 120 s total, cancellation checked between
  chunks and a bounded accumulated body.
- `ILLMClient` gains a streaming generation that yields plain-text deltas and returns the assembled text, validated as
  non-empty and at most 4,096 code points; `finish_reason: "length"` is a failure only when no complete chunk was
  published, because the partial tail is never sent.

### Chunking and delivery

- The cut and the delivery loop are stages of the turn pipeline (`TurnPipeline`, task 133), so an inbound, proactive or
  deferred turn delivers the same way.
- The reply is cut at sentence terminators (`.`, `!`, `?`, `…`) followed by whitespace or the end, and at paragraph
  breaks, never mid-word, into pieces of at most 1,000 characters; no empty piece exists and the pieces together are
  the reply.
- Before each piece after the first, the handler publishes `SendTypingCommand` and waits the natural presence pause
  (`EchoDelayPolicy`); the piece is rendered through the Personality phase's reply style (typos included) and published
  as its own `SendMessageCommand` under the burst's trace.
- Nothing is edited: no `EditMessageCommand`, no provisional message, no edit bucket. The chunks are the reply, and the
  conversation store records each through the existing `MessageSentEvent`, so the prompt and recall later see the same
  several messages the husband saw.
- `brain.live_reply` (true) disables the chunked delivery: the reply is buffered and sent once, as today.
- A stream that fails before its first chunk publishes the fixed fallback; one that fails later stops and logs, leaving
  the complete sentences already sent — an unsent tail is never a fragment.

## Observability

- Add `llm_first_token_seconds`, `reply_chunks_total{status}` and `reply_stream_failures_total`.
- Add `LLM_STREAM_TIMEOUT`.
- Never log partial reply text.

## Technical Decisions

1. Consecutive messages, never one growing message: a person in a chat sends several messages, and a bot that edits one
   text in place reads as a bot; Telegram also limits edits about as tightly as sends.
2. Every chunk ends on a sentence or paragraph boundary, so a cancellation or a failure leaves complete thoughts rather
   than a fragment.
3. Pacing is the typing indicator plus the presence pause already injected — no second rate limiter, because each chunk
   is an ordinary send under the outbound token bucket.
4. Only the reply's final text streams: the tool loop's rounds and the structured side calls do not.

## Target Modules & Interfaces

- **LLM**: the streaming generation on `ILLMClient`, SSE reading in the transport.
- **Brain**: the chunk planner and the handler's delivery loop.
- **Config**: `brain.live_reply` (true).
- **Metrics/tests**: SSE parsing (fragments, comments, `[DONE]`, split UTF-8), the boundary and size caps, no mid-word
  cut, the per-chunk typing indicator and pause on the injected clock, the fallback before the first chunk and the stop
  after it.

## Success Criteria

- [ ] A long reply appears while it is written, as several messages.
- [ ] A chunk never ends mid-word, and no message is edited.
- [ ] A stream failure still ends with a complete reply or the fallback text.
- [ ] The pacing reads as a person typing: one typing indicator and a pause per chunk.
