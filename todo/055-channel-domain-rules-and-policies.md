# 055 — Formalize channel domain rules and pure policy specifications

## Context

`lib/domains/channel_tg/src/tg_channel.cpp` currently embeds access control, chat filtering, rate limiting, and content restrictions inside procedural branches. The repository has additional planned rules in `docs/PROJECT_CONTEXT.md`, `docs/mvp_alpha1.md`, and `todo/`, but there is no binding rule catalog with stable identifiers.

The current implementation includes the husband being allowed before contacts load, live contact additions/removals, self and outgoing message rejection, private-chat and sender filtering, non-text and startup-backlog rejection, duplicate suppression, inbound per-tier quotas, outbound per-chat/global quotas, TDLib flood-wait pauses, and outbound validation. Future media generation also requires an explicit husband-only rule for NSFW/explicit photo generation.

## Scope

Create `docs/DOMAIN_RULES.md` and pure, side-effect-free Policy/Specification types under `lib/domains/channel_tg/src/`. This task defines and tests the decisions; it does not split `tg_channel.cpp` or implement a future image-generation pipeline.

The catalog must distinguish `implemented` rules from `planned` rules. It must record the current private-chat detection behavior accurately and identify the existing `todo/043` `chatTypePrivate` issue rather than silently claiming it is already fixed.

## Acceptance Criteria

- [ ] `docs/DOMAIN_RULES.md` catalogs every access-control, chat-filtering, rate-limiting, and content-restriction rule found in `channel_tg`, `brain`, `llm`, `core`, `docs/PROJECT_CONTEXT.md`, `docs/mvp_alpha1.md`, and relevant `todo/` entries.
- [ ] Every catalog entry has a stable ID using the `RULE-ACCESS-*`, `RULE-CHAT-*`, `RULE-RATE-*`, or `RULE-CONTENT-*` prefix, exact conditions, expected behavior, owning component, and `implemented` or `planned` status.
- [ ] The catalog explicitly records: husband access before contacts load; contact revocation; default-deny sender access; self/outgoing filtering; groups/channels and non-text filtering; startup backlog; deduplication; inbound husband/contact quotas; per-chat/global outbound quotas; TDLib flood-wait behavior; empty/attachment rejection; Brain queue bounds; and husband-only NSFW/explicit photo authorization.
- [ ] Pure policy/specification types have no TDLib, event bus, logger, wall-clock, steady-clock, filesystem, network, or mutable global dependency.
- [ ] Catch2 tests cover every implemented policy rule and reference the corresponding stable `RULE-*` ID in the test name, tag, or an explicit nearby rule reference.
- [ ] Tests cover husband access before contacts load, allowed and revoked contacts, disallowed/non-user senders, self/outgoing messages, non-private and non-text messages, backlog and duplicate decisions, rate-limit tier selection, outbound gate ordering, and husband-only versus non-husband explicit-image authorization.
- [ ] Planned rules are not wired into a disconnected production path; future image-generation authorization is represented as a pure policy contract and documented as awaiting its owning Brain/image flow.
- [ ] `make quick DOMAIN=channel_tg PRESET=clang-22-libcxx-debug` passes.
- [ ] `make gate PRESET=clang-22-libcxx-debug` passes.
- [ ] Because the tests and policy work define rate-limit and concurrent behavior, `make asan PRESET=gcc-15-asan` and `make tsan PRESET=gcc-15-tsan` are run and their results are recorded; a sanitizer runtime failure caused by the host is reported rather than treated as a pass.

## Dependencies

- None for the specification draft.
- The implementation split in task 056 must consume this catalog and preserve its implemented rules.

## Deliverable

`docs/DOMAIN_RULES.md`, pure channel policy/specification source files, and rule-ID-referenced Catch2 tests.
