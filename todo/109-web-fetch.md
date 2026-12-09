# 109 — web: an allowlisted fetch becomes a bounded document

**Status: decided, not implemented.**

## Why

[MVP Web](mvp_web.md) § Ingestion lets her discuss public content the operator allows, and nothing else: configured
RSS feeds and explicit HTTPS URLs, one bounded, sanitized document per source, with no unrestricted crawler anywhere
in the phase.

## Acceptance Criteria

1. `core/` declares `IWebContentSource::fetch`, `ContentDocument` (title, source URL, canonical URL, excerpt, fetched
   at) and `WebContentEvent{trace_id, document}` with `TraceId` first; no HTTP type leaves the adapter.
2. `lib/infra/web` implements the source over `lib/infra/http`, which gains the GET it needs (headers, body limit,
   deadline); a non-HTTPS URL, a redirect off HTTPS or a body over `web.max_body_bytes` is refused before parsing.
3. Limits at the extraction boundary: 10 s deadline, 1 MiB body, 12,000 characters of extracted content, scripts and
   boilerplate stripped, the canonical URL hashed for deduplication and the source URL kept for provenance.
4. RSS parsing accepts the configured feeds only; an explicit URL is accepted only on demand, and no link inside a
   page is followed — the phase's `ponytail:` note records that ceiling and the upgrade path.
5. A rejected page is one `WEB_CONTENT_REJECTED` counter and one `Warn`, never a retried background job; a fetch
   failure is `WEB_FETCH_FAIL`.
6. `web_fetch_total{status}`, `web_fetch_latency_seconds` and `web_bytes` are served on `/metrics`; a full page and
   any credential never reach a log.
7. The `web` section (`enabled`, `feeds`, `fetch_timeout_sec`, `max_body_bytes`, `dedup_minutes`) arrives by the
   procedure in [CONFIGURATION § Adding a setting](../docs/CONFIGURATION.md), validated (HTTPS URLs only, positive
   bounds).
8. `lib/infra/web/tests/` pins URL validation, the body and extraction caps, the sanitization, a redirect off HTTPS
   and the untrusted-content framing, against a scripted transport.
9. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
10. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
11. One commit: `feat(web): an allowlisted fetch becomes a bounded document`, deleting this task file.

## Files

1. `lib/core/include/core/web/` (the source contract and the event; a new `core/events/web.hpp` for the event).
2. `lib/infra/http/` (the GET with limits), `lib/infra/web/` (client, parser, sanitizer, CMakeLists, tests).
3. `lib/core/include/core/config/web.hpp`, `lib/core/src/config/web.cpp`, the `Config` field,
   `config.json.example`, `lib/core/tests/config_test.cpp`.
4. `lib/core/include/core/error.hpp`, `lib/core/src/error.cpp`; `lib/core/include/core/telemetry/itelemetry.hpp`,
   `lib/infra/telemetry/src/metrics.cpp`.
5. `docs/CONFIGURATION.md`, `docs/ARCHITECTURE.md`, `docs/RUNTIME.md`.

## Dependencies

- After 108.

## Out of scope

- The store, the poller and the dedup window — task 110.
- The prompt section — task 111.
- An authenticated search API: a different contract from a configured source.
