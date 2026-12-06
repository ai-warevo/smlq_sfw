# MVP RC 1 — Photo, Voice, Web

## Goal

The bot generates and sends photos, synthesizes voice messages, and analyzes configured public web content while preserving the event-driven Brain/Channel boundary.

## Scope

- Character photo generation through ComfyUI; the generated look follows the character specification ([tools/ComfyUI/character_spec.md](../tools/ComfyUI/character_spec.md)).
- Russian-capable voice-message synthesis through a TTS sidecar.
- RSS/news/public-page ingestion with allowlists and filtering.
- Bounded HTTP clients with retries, deadlines, caching, and resource protection.

## Modules

### ComfyUI Client

- Submit validated versioned workflow JSON through `POST /prompt`.
- Poll `/history/{prompt_id}` until completion, then retrieve output with `/view`.
- Enforce an allowlisted node/input set, 1024×1024 pixel ceiling, one active job per chat, four jobs/hour, and a 10-minute job deadline.
- Generate only on a user request, an approved proactive intent or an explicit workflow; failed jobs are cancelled and purged where ComfyUI supports it.
- Send generated files through the Channel's media command path.

### TTS Client

- Use a Russian-capable Piper voice behind `POST /v1/audio/speech`.
- Validate text, voice, speed 0.5–2.0, and OGG/Opus output.
- Cache by SHA-256 of normalized voice/speed/text/engine version, capped at 2,000 entries and 2 GiB.
- Keep the adapter independent of the sidecar engine so Coqui/XTTS can be evaluated later.

### Web Scraper

- Poll configured RSS feeds every 15 minutes and accept explicit public HTTPS URLs on demand.
- Apply a 10-second deadline, 1 MiB body limit, 12,000-character extracted-content cap, canonical URL hash, and 60-minute per-source deduplication.
- Strip scripts and irrelevant boilerplate before creating `WebContentEvent`; no unrestricted crawler is included.

### External Services Integration

- Reuse the HTTP transport the reply path uses (`infra::llm::IHttpTransport` / `CurlTransport` behind `HttpWorker`, [ARCHITECTURE § Domain Boundaries](../docs/ARCHITECTURE.md#domain-boundaries)); each service keeps its own typed interface (`IImageGenerator`, `ITTSClient`, `IWebContentSource`) — there is no generic `IExternalService`.
- Media jobs are asynchronous and retain `trace_id` from request to file retrieval and Channel command.
- Brain decides when photos or voice are appropriate; service adapters only execute validated requests.

## Observability

- Preserve all Alpha/Beta structured logs, trace ids, error context, health, and metrics.
- Add service request/error/timeout counters, latency histograms, ComfyUI queue depth, TTS cache hit ratio, web items fetched/filtered, and generated-media sizes.
- Add `EXTERNAL_TIMEOUT`, `COMFY_JOB_FAIL`, `COMFY_OUTPUT_INVALID`, `TTS_SYNTHESIS_FAIL`, `TTS_CACHE_ERROR`, `WEB_FETCH_FAIL`, and `WEB_CONTENT_REJECTED` codes.
- Never log raw credentials, full source pages, or generated media bytes.

## Technical Decisions

1. Use a common libcurl-based HTTP adapter with per-service deadlines and bounded retries: two retries for connect/408/429/5xx, none for schema/validation 4xx errors.
2. ComfyUI workflows are JSON templates stored and versioned under the shared workflow volume (`ComfyUI-Shared/workflows/`). The adapter checks prompt id, status, output filename, subfolder, and type before downloading.
3. Piper is the MVP TTS engine because it is lightweight, local, and has Russian voices; `ITTSClient` keeps replacement possible without changing Brain.
4. TTS cache writes use an atomic temporary file and rename. Cache keys include engine version but never trace ids or secrets.
5. Web sources are configured allowlisted RSS/public hosts. Content is treated as untrusted input and receives a duplicate/relevance filter before memory or Brain ingestion.
6. Photos and voice are represented by typed requests/responses and sent through Channel media commands; no direct TDLib calls from service clients.
7. **Explicit media is the husband's alone.** Explicit/NSFW photo generation is authorised on the husband's request only — never a contact's, never a proactive intent — and is refused otherwise with the rule named (RULE-CONTENT-08). It lands behind a `core` seam that receives the sender's identity from the message.

## Target Modules & Interfaces

- **ComfyUI**: `IImageGenerator::generate`, `ImageGenerationRequest`, `ImageGenerationResponse`.
- **TTS**: `ITTSClient::synthesize`, `SpeechRequest`, `SpeechResponse`.
- **Web**: `IWebContentSource::fetch`, `WebContentEvent`, `ContentDocument`.
- **HTTP/events**: `IHttpClient`; `ExternalServiceErrorEvent` (event). Image and speech calls are queries on `IImageGenerator` / `ITTSClient` ([ARCHITECTURE § Domain Boundaries](../docs/ARCHITECTURE.md#domain-boundaries)), their request/response structs are method parameters.
- **Channel**: media-send methods/commands for photo and voice files; upload uses TDLib `uploadFile`, then message input media functions in the implementation boundary.
- **Tables/files**: optional `web_documents` metadata and content hashes; generated audio/image files under `data/user`.
- **Metrics/tests**: fake HTTP/Comfy/TTS responses, cache eviction, workflow validation, URL filtering, and timeout/retry tests.

## Success Criteria

- [ ] Bot generates photos and sends them to chat.
- [ ] Bot sends Russian-capable voice messages.
- [ ] Bot analyzes configured RSS/news/public content and can discuss it.
- [ ] LLM, ComfyUI, TTS, and scraper services remain stable under their limits.
- [ ] External-service errors are handled gracefully with traceable codes and metrics.
- [ ] TTS cache works and photo generation does not overload resources.
