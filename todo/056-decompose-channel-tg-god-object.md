# 056 — Decompose `TgChannel` into tactical DDD units

## Context

`lib/domains/channel_tg/src/tg_channel.cpp` is 1,818 lines and combines TDLib authentication, connection and shutdown state machines, request tracking, prompt-thread coordination, session/proxy setup, message filtering, contact allowlist state, deduplication, inbound/outbound rate limiting, event publication, and outbound TDLib command construction.

The file's size makes it easy to change an invariant in one procedural branch without noticing the other callers. The public contract is intentionally small: `create_channel()` returns the lifecycle-only `core::channel::IChannel`; TDLib must remain private to `channel_tg`; domains must continue to communicate through core contracts and the event bus.

## Scope

Split the implementation into small cohesive private units under `lib/domains/channel_tg/src/`, leaving `TgChannel` as a thin facade and preserving the existing public API and runtime behavior. Use task 055's rule catalog as the behavioral specification.

The split should separate side-effect-free policies/specifications from stateful components and TDLib adapters. Candidate boundaries include inbound message policy, content/access policy, token-bucket and flood-pause limiting, contact allowlist/deduplication state, authentication state handling, request/response tracking, outbound command construction, and lifecycle/receive-loop orchestration. Choose boundaries based on ownership and synchronization rather than mechanical line slicing.

## Acceptance Criteria

- [ ] `TgChannel` remains the only public channel facade and continues to implement the existing lifecycle-only `IChannel`; no public event, command, or storage contract changes.
- [ ] `TgChannel` delegates policy decisions to focused private units and no longer owns unrelated business rules, TDLib translation, prompt input, request bookkeeping, and rate-limit algorithms in one implementation unit.
- [ ] Every affected production `.cpp` is at most 500 physical lines and has one documented responsibility; no new God Object or speculative abstraction is introduced.
- [ ] Pure policies remain free of TDLib, event bus, logging, threads, filesystem, network, and ambient clocks. Stateful limiters and caches receive their clock/seams through existing constructor injection.
- [ ] `src/td_client.cpp` remains the only translation unit that includes `td/telegram/Client.h`; `TgChannel` continues to talk to the injected `ITdClient`, and `Td::TdStatic` remains private in `channel_tg`.
- [ ] Receive-loop threading, prompt-thread shutdown, lifecycle transitions, request tracking by request kind, bounded pending tables, provisional-send trace correlation, and explicit TDLib close ordering remain unchanged.
- [ ] Husband/contact access, self/outgoing filtering, private/group/channel filtering, non-text and backlog filtering, deduplication, inbound and outbound rate limits, 429 pauses, outbound validation, secret redaction, and stable error codes retain the behavior specified by `docs/DOMAIN_RULES.md`.
- [ ] `lib/domains/channel_tg/CMakeLists.txt` lists all new implementation and test sources with the existing dependency boundaries intact.
- [ ] Existing FakeTdClient integration tests continue to exercise the real facade, and new focused unit tests reference the relevant `RULE-*` IDs.
- [ ] `make quick DOMAIN=channel_tg PRESET=clang-22-libcxx-debug` passes.
- [ ] `make gate PRESET=clang-22-libcxx-debug` passes.
- [ ] As this task changes threads, shutdown, synchronization, and rate limiting, `make asan PRESET=gcc-15-asan` and `make tsan PRESET=gcc-15-tsan` are run; host sanitizer failures are recorded explicitly.
- [ ] Since CMake sources and private implementation files change, `make test PRESET=gcc-15-debug` also passes.

## Dependencies

- Depends on task 055 for the binding rule catalog and policy contracts.
- Task 056 must be completed before task 057 updates governance claims about the resulting structure.

## Deliverable

A decomposed `channel_tg` implementation with a thin `TgChannel` facade, focused private tactical DDD units, updated CMake source lists, and preserved integration behavior.
