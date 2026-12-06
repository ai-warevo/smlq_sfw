# 061 — Write the binding domain rule catalog

## Context

The business rules of `channel_tg` and `brain` — who may talk to the bot, which messages are answered, what is rate-limited and what is refused on the way out — live inside procedural branches of `tg_channel.cpp` and in prose spread over `docs/PROJECT_CONTEXT.md` (decisions 2–6, 26), `docs/mvp_alpha1.md` and `docs/CONFIGURATION.md`. Nothing names them by a stable identifier, so a refactor can change one without any document noticing, and a test cannot say which rule it pins.

## Scope

Write `docs/DOMAIN_RULES.md`: every access-control, chat-filtering, rate-limiting and content-restriction rule found in `channel_tg`, `brain` and `core` (the configuration contract only), each with a stable ID, its exact conditions, the expected behaviour, the owning unit, a status and the Catch2 test case that pins it. This task is documentation only: no policy type is written here and nothing planned gets code.

Status vocabulary: `implemented` means the rule is in the tree and a named test case asserts it; `planned` means it is decided in a phase document but has no code, and it arrives as compiling code with its first caller (AGENTS.md § Comments). A rule with neither is not in the catalog.

## Acceptance Criteria

- [ ] `docs/DOMAIN_RULES.md` exists and uses the prefixes `RULE-ACCESS-*`, `RULE-CHAT-*`, `RULE-RATE-*`, `RULE-CONTENT-*`; every entry states its conditions, behaviour, owning unit (the function that decides today), status, and for `implemented` rules the name of the Catch2 case that pins it.
- [ ] Implemented rules recorded: husband admitted from construction (before contacts load); `husband_user_id = 0` pins nobody; default-deny sender access; `getContacts` rebuilds the allowlist from scratch, husband first; `updateUser.is_contact` adds and removes live with the husband pinned; `getContacts` failure keeps the filter closed and retries with capped back-off; rejected code/password re-asked up to `auth_max_attempts` and everything else terminal.
- [ ] Chat rules recorded: outgoing and self-sent dropped; chat kind taken only from `updateNewChat`, private only; sender kind taken only from `updateUser`, regular only (bots and deleted accounts dropped even when admitted); non-text and empty text dropped; startup backlog cut from Telegram's `unix_time` at `authorizationStateReady` (strict `<`, no host clock, and no `unix_time` before ready is a terminal `channel_connection_fail`); deduplication of `(chat_id, message_id)` for 10 minutes, bounded to 128, recorded at the publish; after `stop_accepting()` every message is dropped.
- [ ] Rate rules recorded: configured limits must be positive (`config_invalid`, RULE-RATE-00); per-sender bucket with a husband tier, applied before any side effect; per-chat `message_rate`; process-wide `outbound_rate` on every throttled request; gate order flood-wait → chat → global with a flood wait costing no token; a TDLib 429 pauses every outbound request for the stated retry-after (30 s fallback), extend-only, logged as `channel_rate_limit`; bucket maps bounded to 1024; brain `HandlerLimits` 32 / 8 with overflow dropped at `Warn` with the trace; brain per-chat order after `drain()`.
- [ ] Planned rules recorded with their phase and no code: groups/channels only behind an explicit setting (RC 2); management commands need an owner command and a confirmation (RC 2); the generation cap rides on `max_inflight` (Alpha 2); proactive limits (Beta 2); explicit/NSFW image generation on the husband's request only (RC 1).
- [ ] The catalog states that the `chatTypePrivate` detection issue of task 043 is fixed (`79de87dd`) and does not describe it as open.
- [ ] `docs/PROJECT_CONTEXT.md` has a new decision 36 recording the husband-only explicit-media rule, so the planned entry has an owner-approved source.
- [ ] `README.md` docs list, `docs/DEVELOPMENT.md` § Architecture rules and `docs/ARCHITECTURE.md` § Event Flow link the catalog.
- [ ] `make gate PRESET=clang-22-libcxx-debug` passes.

## Dependencies

- None. Every later task of the series (062–074) cites rule IDs from this catalog.

## Deliverable

`docs/DOMAIN_RULES.md`, decision 36 in `PROJECT_CONTEXT.md`, and the three links to it.
