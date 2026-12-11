# The model client

`infra::llm::LlamaClient` answers `core::llm::ILLMClient` and `infra::speech::SpeechTranscriber` answers
`core::media::ITranscriber`. Both leave the process through `infra/http`; this page is the protocol each speaks and the
failures each answers with.

## The reply contract

`infra::llm::LlamaClient` POSTs `make_chat_completion_body(...)` to `<llm.endpoint>/v1/chat/completions`. The body
carries:

- the configured `model`;
- the messages in order — `system` = the approved profile's persona, else `llm.system_prompt`, then the bounded
  sections, the recent window and the current message, built by `brain::IPromptBuilder` inside the shared budget of
  [MEMORY.md § Prompt budget](MEMORY.md#prompt-budget);
- `temperature 0.7`, `top_p 0.9`, `max_tokens 1024`;
- one grammar per request — either the native `tools` payload with `tool_choice: "auto"` and
  `parallel_tool_calls: true`, or a structured side call's JSON Schema as `response_format`, never both.

A reply turn carries neither grammar: its answer is plain assistant `content`, or a tool-call turn, or both.

The server's context is 8,192 tokens ([DOCKER](DOCKER.md#profiles)) and the system prompt is budgeted at 1,200 of them
([CONFIGURATION](CONFIGURATION.md#keys)). The deployed `docker/gemma-chat-template.jinja` renders exactly this protocol
— the `<tools>` preamble, an assistant turn's `<tool_call>` blocks and each `role: "tool"` result as `<tool_response>`
([DOCKER § Profiles](DOCKER.md#profiles)).

## What a turn is accepted as

A turn is accepted as one of three shapes:

- a **text turn** — non-empty `content`, at most 4,096 code points;
- a **call turn** — at most four calls, each with a non-empty name and one JSON object of at most 8 KiB as its
  arguments;
- **both** — the calls win and the text is context only.

A turn with neither is `llm_invalid_response`.

The calls are replayed as an assistant turn carrying `tool_calls` and then one `role: "tool"` turn per call id; an id
the server omitted or repeated is synthesized as `call_<round>_<index>`, so the replay correlates by construction.

A reply carries no action object: a photo or a voice note is a tool of the phase that owns it, so no later phase adds a
second way to ask for something.

## Deadlines and retries

Each attempt has a 2 s connect and a 45 s total deadline, and at most two retries follow — after 250 ms, then 1 s — only
for a connect failure (reset, refused, DNS), an HTTP 408, 429 or 5xx.

A timeout is never retried (a second 45-second wait is a worse answer than the first) and neither is any other 4xx (a
request this client will keep getting wrong).

The transport itself (`infra/http`) has no retry policy and speaks for no one client: no HTTP response arrives as
`http_unavailable` (800) or, for a deadline, `http_timeout` (801). The LLM adapter answers in its own vocabulary:

- `llm_unavailable` (300: the transport failed, 408, 5xx);
- `llm_timeout` (301: a deadline);
- `llm_rate_limited` (303: 429);
- `llm_invalid_response` (302: any other non-2xx status; a turn cut by `max_tokens`, which llama.cpp answers with `200`
  and `finish_reason == "length"`; an empty turn, an overlong reply, a malformed call);
- `embedding_dimension_mismatch` (304: the embedding server answered a vector of another size than
  `llm.embedding_dimension`).

The process-wide cap is two concurrent requests — `HttpWorker`'s thread count, so a third call waits its turn. Its
`stop()` is idempotent, joins the threads, and fails a call that arrives afterwards instead of queueing it for a thread
that no longer exists. Per-chat order is `HandlerRunner`'s, as for every handler.

## The transport

The transport (`lib/infra/http`, shared with the transcriber) is hardened against the endpoint as well:

- the response body is capped at 1 MiB after transparent decompression — a larger one is a short write, so
  `CURLE_WRITE_ERROR` and `http_unavailable`, instead of an allocation a small compressed body can inflate without
  bound, which would have ended in a `bad_alloc` inside libcurl's C write callback;
- every `curl_easy_setopt` is checked;
- the `Content-Type` is the caller's (a multipart body names the boundary its parts were built with);
- the handle is forced direct (`CURLOPT_PROXY ""` with `NOPROXY "*"`), because libcurl reads `http_proxy`/`ALL_PROXY` on
  its own and the process names no proxy for the model transport.

The `usage` token counts are clamped to `int32` after a type check rather than narrowed by `get<int32_t>()`, which
`static_cast`s: a count past the type would arrive as a negative number that the log and the metric then carry as fact.

The validator answers with a reply or an `Error`, never an exception, whatever the envelope.

## What the client logs

The logs carry the trace, the HTTP status or error code, the attempt, the prompt and completion token counts and the
call count (`llm: completion ok` at Debug, `llm: rejecting completion` / `HTTP <status>` / `transport failed` at Error,
`transient failure … retrying` at Warn, `brain: llm reply` with the turn's rounds and calls at Info). The message names
what was wrong, never the content, a tool's arguments or a tool's result.

Every completion is also one `llm_requests_total{status}` increment and one `llm_generation_latency_seconds`
observation, reported by the loop with the same code the log carries
([RUNTIME § Health endpoint](RUNTIME.md#health-endpoint)).

The composition root wraps that one client in `brain::TracingLlmClient`, so each `generate` is also one metadata-only
step in the turn journal; the handler is unchanged and the wrapper's writer is fail-open
([Runtime § Turn traces](RUNTIME.md#turn-traces)).

## Embeddings

`ILLMClient::embed` is the adapter's second server: `<llm.embedding_endpoint>/v1/embeddings`, one attempt with a 2 s
connect and a 10 s total deadline, its own two worker threads, and one answer whose size is pinned against
`llm.embedding_dimension` — a different size is `embedding_dimension_mismatch`, a counted skip, never a comparison
([MEMORY.md § Recall](MEMORY.md#recall)).

## Structured side calls

Two more schemas travel the same way, and the client validates only that each answer is one JSON object, which it hands
back in `GenerateResponse::text` for `brain::TurnPipeline` to range-check:

- `facts` sends `{facts: [{key, value, confidence}]}` — at most three facts, a key of at most 64 characters, a value of
  at most 512, a confidence in 0..1 ([MEMORY.md § Facts](MEMORY.md#facts));
- `mood` sends the reply's proposal, `{valence_delta, arousal_delta, energy_delta}`, three numbers in −1..1
  ([MEMORY.md § Mood](MEMORY.md#mood)).

A request may also carry its own `bound` — a deadline, a retry count and an output reserve — which narrows the
configured 45 s, two and 1,024 and never widens them; the extraction's is 10 s and one retry, the proposal's 10 s, no
retry and 64 tokens.

## Hearing: the speech client

`infra::speech::SpeechTranscriber` answers `core::media::ITranscriber`: one `multipart/form-data` POST to
`<media.transcription.endpoint>/v1/audio/transcriptions`, with:

- a `model` part (`media.transcription.model`);
- the caller's `language` when it has one;
- the note's bytes as the `file` part named `voice.<subtype>` — a mime that could end a header line is sent as
  `application/octet-stream` instead, so nothing from the message becomes a second header or a path.

The boundary is the note's own digest, so it cannot appear inside the audio; the digest is also the cache key and the
only part of a note a log may ever name.

The deadline is a 2 s connect and 20 s in total, and at most one retry after 250 ms, under the LLM client's rule: a
transient failure (no answer, 408, 429, 5xx) is repeated once, a timeout or any other 4xx is not.

A non-2xx status, a body that is not one JSON object or one without a `text` is `transcription_fail` (902); so is an
empty note, which is refused before any request.

Each request is one `transcription_requests_total{status}` increment and one `transcription_latency_seconds` observation
— `ok`, `error` or `timeout`, and a cache hit moves neither because it makes no call. Transcripts are cached by the
SHA-256 of the model and the bytes, 1,000 entries or 64 MiB of the audio they stand for, oldest evicted first, in a
store of its own and not Seeing's ([RUNTIME § Health endpoint](RUNTIME.md#health-endpoint)).

## Seeing: the describer

`infra::llm::LlamaDescriber` answers `core::media::IImageDescriber` against the reply server — the one llama.cpp
instance that loads Gemma 3 and its vision projector, so Seeing adds a requester and no service
([DOCKER § Profiles](DOCKER.md#profiles)). One `POST` to `<llm.endpoint>/v1/chat/completions` whose single user turn
is two content parts:

- `{"type": "text", "text": <prompt>}` — the describer's instruction (the adapter's own; part of the cache identity);
- `{"type": "image_url", "image_url": {"url": "data:<mime>;base64,<bytes>"}}` — the image as a base64 data URI. A
  mime that could confuse the URI (a control byte, a quote, a comma or a semicolon) is sent as
  `application/octet-stream`, which the server sniffs from the bytes.

The model is `media.vision_model`, or `llm.model` when that is empty; the sampling is `temperature 0.2`, `max_tokens
1024`, no schema, no tools. The deadline is a 2 s connect and 30 s in total, and at most one retry after 250 ms, under
the same transient rule as Hearing. A non-2xx status, a body that is not one completion with a text, or a turn cut by
`max_tokens` is `vision_fail` (903); an empty image is `media_unsupported` (904), refused before any request.

The answer is cut to `media.description_max_chars` code points — never inside one — at the adapter, the last place the
bound can be, and the cut text is what is cached.

Each request is one `vision_requests_total{status}` increment and one `vision_latency_seconds` observation — `ok`,
`error` or `timeout`; a cache hit and a refused empty image move neither. Descriptions are cached by the SHA-256 of the
model, the prompt and the bytes, 1,000 entries or 64 MiB of the images they stand for, oldest evicted first, in a store
of its own and not Hearing's.

## What pins this contract

`lib/infra/speech/tests/speech_test.cpp` pins the multipart request field by field, both deadlines, the retry and its
two refusals, the cache identity, the counters — and that no log line carries the note or its text — through a scripted
transport, and `transcript_cache_test.cpp` the digest and both bounds.

`lib/infra/llm/tests/llm_test.cpp` pins the plain-text request, the tools request, the assistant/tool replay and the
mood request field by field and every retry and rejection path through a scripted transport, and `facts_schema_test.cpp`
the facts request, its schema, the one-JSON-object rule and the bound. The WireMock double
([LOCAL](LOCAL.md#test-double-for-http-services)) speaks the same protocol over a real socket, for a run against a
server.
