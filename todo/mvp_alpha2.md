# MVP Alpha 2 — LLM

## Goal

The bot replies meaningfully through the local Qwen3-VL-8B model served by llama.cpp. The Alpha 1 echo path becomes a context-aware response path while Telegram typing and delay behavior remain intact. Local inference is an MVP contract: no hosted LLM API is part of it.

## Scope

- Integration with the local llama.cpp OpenAI-compatible API on port 6969.
- Basic prompt from the current message and minimal system/personality context.
- Text replies through the existing Telegram Channel, with typing status and bounded natural delays.
- Embedding client seam retained for Beta 1; no memory search is required in this phase.

## Modules

### LLM Client

- Use an HTTP client based on libcurl and `POST /v1/chat/completions`.
- Use the configured Qwen3-VL-8B GGUF model and the JSON Schema in § LLM response schema.
- Keep a separate `/v1/embeddings` method for the later `nomic-embed-text-v1.5` model (mean pooling, dimension 768). Generation stays on Qwen3-VL-8B, so generation quality and embedding-index compatibility never couple.
- Apply a 2-second connect deadline, 45-second total deadline, and at most two retries (250 ms, 1 s) for connect/408/429/5xx failures.
- Convert HTTP, JSON, empty-output, and timeout failures into stable error codes.

### Prompt Builder

- Build a prompt from system/personality text, the current user message, and a bounded recent context.
- Request `reply` plus `actions` JSON; reject unknown fields, empty replies, overlong strings, and invalid action kinds.
- Normalize the validated response into `GenerateResponse` (the return value of `ILLMClient::generate`); arbitrary prose around JSON is invalid.

### Brain

- Subscribe to `MessageReceivedEvent`.
- Build a prompt, `co_await` the typed LLM interface, and process the returned `GenerateResponse` (a query on a core interface, never a bus round trip).
- Publish `SendMessageCommand` with the same `trace_id` and reply target.
- Preserve per-chat serial ordering while allowing limited parallelism across chats.

### Telegram Channel

- Send text with TDLib `sendMessage`.
- Send typing with TDLib `sendChatAction` and `chatActionTyping`.
- Keep Alpha 1 filtering, rate limits, and presence delays.

### Presence delay

The Alpha 1 pause is `brain::EchoDelayPolicy`'s decision (`NaturalEchoDelay` by default; the 1.5–3 second range is a tested contract, pinned by `test_echo.cpp`). Alpha 2 replies are text someone reads as typed, so this is the phase that adds a response-length component to the policy — with a rate it can name. No length component exists before then, and none is to be added without one.

## Observability

- Extend structured logs with model name, HTTP status, prompt/completion token counts, retry number, and latency.
- Preserve the Alpha 1 trace id and error context through Brain, HTTP, and Channel.
- Add `LLM_UNAVAILABLE`, `LLM_TIMEOUT`, `LLM_INVALID_RESPONSE`, and `LLM_RATE_LIMITED` codes.
- Add Prometheus counters for LLM requests/errors/timeouts/retries and a generation-latency histogram; keep incoming/outgoing and end-to-end metrics.

## Technical Decisions

1. Use llama.cpp's `/v1/chat/completions` endpoint and JSON Schema response format. The accepted response is the exact schema in § LLM response schema, with `max_tokens=1024`, `temperature=0.7`, and `top_p=0.9`.
2. Keep an 8,192-token context allocation: system/personality 1,200, current message 800, recent context 2,000, task instructions 700, and output reserve 1,100; unused future memory budget remains available to Beta 1.
3. Serialize requests per `chat_id` and cap process-wide generation at two concurrent requests. Use `aw::tpl::threading::tasks::Task`, `TaskGroup`, `co_spawn` with an error handler, `CancellationTokenSource`, and `when_all` where needed.
4. Retry only transient failures. Never retry schema errors or other 4xx responses; publish a short fallback `SendMessageCommand` after an exhausted transient failure.
5. The HTTP adapter owns URL, headers, deadlines, and status mapping. Brain depends on `ILLMClient`, not libcurl or JSON transport details.
6. Embeddings are exposed through `ILLMClient::embed` but are disabled in Alpha 2; Beta 1 selects the pinned 768-dimensional embedding model.

## Target Modules & Interfaces

- **LLM service**: `ILLMClient::generate(GenerateRequest, CancellationToken) -> Task<std::expected<GenerateResponse, Error>>` and `embed(EmbeddingRequest, CancellationToken) -> Task<std::expected<EmbeddingResponse, Error>>`. These are queries on a core interface, not bus messages ([ARCHITECTURE § Domain Boundaries](../docs/ARCHITECTURE.md#domain-boundaries)); there is no generic `IExternalService`, each external service gets its own typed interface.
- **HTTP**: `IHttpClient`, `HttpRequest`, `HttpResponse`, deadline and retry policy. The adapter is exercised against the WireMock double `http-mock` ([DEPLOYMENT](../docs/DEPLOYMENT.md#test-double-for-http-services)), whose mappings mirror the live llama.cpp envelope; the real servers are `http://llama-server-cpu:6969` and `http://llama-server-gpu:6969`.
- **Brain**: `IPromptBuilder::build`, `IResponseValidator`, `IConversationOrchestrator`.
- **Events/commands**: `ExternalServiceErrorEvent` (event), `SendMessageCommand` (command). The LLM request/response is not on the bus.
- **Tables**: none; prompts and responses are not persisted until Beta 1.
- **Metrics**: `llm_requests_total`, `llm_errors_total`, `llm_timeouts_total`, `llm_generation_latency_seconds`, plus Alpha 1 metrics.

## LLM response schema

`/v1/chat/completions` asks for this schema with `temperature=0.7`, `top_p=0.9`, `max_tokens=1024`. The accepted object is `{reply: string, actions: [{kind: "none"|"image"|"voice", prompt?: string}]}`: `reply` is 1–4096 UTF-8 characters, `actions` at most 4 items, additional properties rejected, no prose around the JSON.

```json
{
  "type": "object",
  "additionalProperties": false,
  "required": ["reply", "actions"],
  "properties": {
    "reply": {"type": "string", "minLength": 1, "maxLength": 4096},
    "actions": {
      "type": "array", "maxItems": 4,
      "items": {
        "type": "object", "additionalProperties": false,
        "required": ["kind"],
        "properties": {
          "kind": {"type": "string", "enum": ["none", "image", "voice"]},
          "prompt": {"type": "string", "maxLength": 512}
        }
      }
    }
  }
}
```

## Success Criteria

- [ ] Bot connects to the local LLM on port 6969.
- [ ] Bot replies meaningfully through LLM output.
- [ ] Prompt contains the current message and bounded context.
- [ ] Typing status and Alpha 1 delays remain functional.
- [ ] Multiple chats do not reorder messages within one chat.
- [ ] LLM timeout, unavailable, rate-limit, malformed JSON, and empty-output cases are handled gracefully.
- [ ] Bot runs stably over long periods with traceable metrics and logs.
