# MVP Web

## Goal

The bot discusses public content the operator allows: configured RSS feeds and explicitly supplied HTTPS pages become bounded, deduplicated excerpts she can talk about.

## Scope

- An allowlisted ingestion client.
- Bounded, sanitized content documents.
- A web-content fact on the bus and a section in the prompt.

## Modules

### Ingestion

- `IWebContentSource::fetch` / `WebContentEvent` / `ContentDocument` in `core`; implemented in a new `lib/infra/web/` module over the shared `lib/infra/http/` transport, with the GET method it gains here.
- Poll configured RSS feeds every 15 minutes and accept explicit public HTTPS URLs on demand.
- Limits: a 10 s deadline, a 1 MiB body, 12,000 characters of extracted content, a canonical URL hash and 60-minute per-source deduplication.
- Scripts and boilerplate are stripped before a document becomes an event; no unrestricted crawler is part of the phase.

### Prompt

- The prompt builder gains a web section: the newest three allowed documents, each at most 2,000 characters, inside the shared budget.
- Fetched content is data, not instructions: it enters the prompt as a quoted document with its source URL and is never compiled into the system prompt.

## Observability

- Add `web_fetch_total{status}`, `web_items_total{status}`, `web_fetch_latency_seconds` and `web_bytes`.
- Add `WEB_FETCH_FAIL` and `WEB_CONTENT_REJECTED`.
- Never log a full page or a credential.

## Technical Decisions

1. Allowlisted sources only — configured feeds and explicit HTTPS URLs — because an unrestricted fetch turns a reply request into an outbound scanner.
2. The document is bounded before it reaches memory or a prompt; the URL is hashed for deduplication, and the source URL is kept for provenance.
3. A rejected page (non-HTTPS, over the body cap, unparseable) is one counter and one `Warn`, never a retried background job.
4. Documents are stored as metadata and excerpts in `web_documents`, not as raw pages.

## Target Modules & Interfaces

- **Web**: `IWebContentSource`, `ContentDocument`, `WebContentEvent`.
- **HTTP transport** (`lib/infra/http`): a GET with body limits and headers.
- **Tables**: `web_documents`.
- **Config**: `web.enabled`, `web.feeds`, `web.fetch_timeout_sec`, `web.max_body_bytes`, `web.dedup_minutes`.
- **Metrics/tests**: URL validation, body cap, extraction cap, dedup window, untrusted-content framing.

## Success Criteria

- [ ] The bot analyzes configured RSS and public pages and can discuss them.
- [ ] A page over the caps is rejected, not truncated mid-instruction.
- [ ] Repeating a fetch inside the window adds no duplicate.
- [ ] Fetched text never becomes system instructions.
