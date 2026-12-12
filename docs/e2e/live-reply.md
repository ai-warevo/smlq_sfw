# Live reply

Three cases pin the reply that appears while it is written, on the turn's own graph: the real pipeline over a scripted
model that streams its text delta by delta and holds between two of them, with the pause and the clock injected. The
socket protocol of the stream is [LLM § Streaming](../LLM.md#streaming)'s, pinned by `lib/infra/llm/tests/stream_test.cpp`
against a scripted transport; what is pinned here is what the turn does with the text it is handed.

**Sources:** [EVENT_FLOW § A reply sent while it is written](../EVENT_FLOW.md#a-reply-sent-while-it-is-written),
[LLM § Streaming](../LLM.md#streaming), [RUNTIME § Health endpoint](../RUNTIME.md#health-endpoint),
[DOMAIN_RULES § Content](../DOMAIN_RULES.md#content--what-may-be-sent-and-how-a-refusal-is-reported)

### E2E-LIVE-01 — A reply is sent piece by piece while it is still being written
- **Tag:** [auto-e2e] · drive=graph · source: [EVENT_FLOW § A reply sent while it is written](../EVENT_FLOW.md#a-reply-sent-while-it-is-written),
  [RULE-CONTENT-09](../DOMAIN_RULES.md#content--what-may-be-sent-and-how-a-refusal-is-reported)
- **Setup:** the reply pipeline with no tool catalog and `brain.live_reply` on; a delay policy of 1,500 ms and a sleeper that never suspends; the model streams three deltas — a sentence over forty characters with the blank after it, a second one the same way, and `Tail.` — and holds after each until the case lets it go
- **Action:** the husband's message is handed to the pipeline and the case releases the three deltas one at a time
- **Assert:**
  - reply: nothing is sent after the first delta — its end is the end of what arrived; one message after the second, `The first sentence is long enough to leave while she writes.`, while the stream is still open; a second after the third delta; and `Tail.` once the stream has ended. Three messages, each a reply to the husband's message under the turn's trace, and nothing is edited
  - action: two `SendTypingCommand` after the burst's own — one before each later piece; three pauses asked of the injected sleeper, the presence pause and one per later piece, 1,500 ms each
  - metrics: `reply_chunks_total{status="ok"} += 3`; `reply_chunks_total{status="fallback"}` and `reply_stream_failures_total` stay 0
  - metrics: `llm_first_token_seconds_count += 1`
  - log: one `brain: reply delivered` at `Info` carrying `pieces=3 status=ok`

### E2E-LIVE-02 — A stream that fails before its first piece answers with the fallback, once
- **Tag:** [auto-e2e] · drive=graph · source: [EVENT_FLOW § A reply sent while it is written](../EVENT_FLOW.md#a-reply-sent-while-it-is-written),
  [LLM § Streaming](../LLM.md#streaming), [RULE-CONTENT-09](../DOMAIN_RULES.md#content--what-may-be-sent-and-how-a-refusal-is-reported)
- **Setup:** the same pipeline; the model streams one unfinished sentence and then fails with `llm_stream_timeout`
- **Action:** the husband's message is handed to the pipeline and the case releases the delta
- **Assert:**
  - reply: one message, the fixed fallback text; the unfinished sentence is not sent
  - action: one `SendTypingCommand` and one pause, the burst's own
  - action: the mood proposal is not asked — the server that just failed is not asked again
  - metrics: `reply_chunks_total{status="fallback"} += 1`; `reply_chunks_total{status="ok"}` stays 0; `reply_stream_failures_total += 1`
  - log: one `brain: llm failed` at `Error` naming `llm_stream_timeout`, and one `brain: reply delivered` at `Info` carrying `pieces=1 status=fallback`; no line at any level carries the unfinished sentence

### E2E-LIVE-03 — A stream that fails behind its first piece stops on what was sent
- **Tag:** [auto-e2e] · drive=graph · source: [EVENT_FLOW § A reply sent while it is written](../EVENT_FLOW.md#a-reply-sent-while-it-is-written),
  [RULE-CONTENT-09](../DOMAIN_RULES.md#content--what-may-be-sent-and-how-a-refusal-is-reported)
- **Setup:** the same pipeline; the model streams the first sentence with the blank after it, then an unfinished second sentence, and fails with `llm_timeout`
- **Action:** the husband's message is handed to the pipeline and the case releases both deltas
- **Assert:**
  - reply: one message, `The first sentence is long enough to leave while she writes.`; the unfinished sentence is not sent as a fragment, no fallback follows and nothing is retracted
  - action: one `SendTypingCommand` and one pause — nothing waited behind the first piece; the mood proposal is not asked
  - metrics: `reply_chunks_total{status="ok"} += 1`; `reply_chunks_total{status="fallback"}` stays 0; `reply_stream_failures_total += 1`
  - log: one `brain: reply stopped` at `Warn` carrying `pieces=1 status=stopped` and the `trace_id`; no `brain: llm failed` line, and no line at any level carries the unfinished sentence

## Notes

- **Graph, not process, and why.** The installed bot ships a tool catalog, and a turn with a tool to call is asked whole
  ([EVENT_FLOW § A reply sent while it is written](../EVENT_FLOW.md#a-reply-sent-while-it-is-written)), so a `drive=process`
  case against the double never reaches the stream today. The three cases above run the real `TurnPipeline` with the
  catalog empty — the condition under which it streams — over the scripted model of `lib/domains/brain/tests/test_live_reply.cpp`.
- **What stays a unit case.** The delivery a shutdown cancels, the setting switched off, and the two turns that are
  asked whole and cut the same way are pinned beside the three cases in the same file; they change no surface a second
  runner could read differently, so they carry no catalog ID.
