# 014 — Brain answers one conversation at a time, like a person

**Status: decided, not implemented.** The three open decisions were taken by the owner (§ Decisions); the change
lands when this task is picked up, in the order the § Files list gives.

## Why

The runner serialises per chat and runs chats concurrently (up to 32 in flight). Two devices writing at once got
two replies at once. The bot is a companion, not a support desk: one attention lane, one conversation at a time,
the husband first. The TDLib receive thread is untouched by this — it was never part of the problem (one thread,
`RULE`s unchanged).

## Acceptance Criteria

1. **One lane.** At most one `handle()` runs at a time across all chats. A message from chat B that arrives while
   chat A is being handled waits; it is not handled concurrently. The pinned case
   `brain: events for two different chats are handled concurrently` is inverted into
   `brain: a second chat waits until the first reply is done` `[RULE-BRAIN-01]`.
2. **Coalesced, not queued per chat.** The waiting queue holds **at most one entry per `chat_id`** — a batch.
   Messages for a chat already waiting join its batch in `message_id` order; no second queue item. A chat that is
   *being handled* is not waiting: a message that arrives then creates a new waiting entry (one, however many
   arrive). `[RULE-BRAIN-02]`
3. **No preemption.** An in-flight reply runs to completion; priority reorders only the waiting queue. `[RULE-BRAIN-01]`
4. **The husband first.** The waiting queue is two tiers, FIFO within each: messages whose `sender_user_id` equals
   `telegram.husband_user_id` (the predicate is injected; the runner infers nothing from ids) leave before any
   other chat's. `[RULE-BRAIN-03]`
5. **Bounded, loud, silent.** The waiting queue holds at most `HandlerLimits::max_waiting_chats` (16) *contacts*.
   A contact's chat arriving when that many wait is dropped whole with one `Warn` naming `trace_id` and `chat_id`
   (`brain: message dropped trace_id={t} chat_id={c} — waiting queue full`), and nothing is sent to that chat:
   no fallback, no "busy" text. The husband's chat is never dropped for a full queue (decision 1). `[RULE-BRAIN-04]`
6. `HandlerLimits::max_queue_per_chat` is removed (it bounds nothing now); `max_inflight` keeps bounding the total
   messages held (in flight + every batch, husband included) so a burst still cannot grow memory without bound. A
   message over `max_inflight` is dropped as today. `[RULE-BRAIN-04]`
7. Shutdown is unchanged: `stop()` cancels the in-flight handler, joins it, and the waiting queue is released
   without replies. The existing lifecycle cases stay green.
8. **Metrics** (decision 3): `brain_waiting_chats` (gauge: chats waiting) and
   `brain_messages_dropped_total{reason="lane_full|inflight"}` (counter) are served on `/metrics` through
   `core::ITelemetry`, labelled by a `DropReason` enum — a waiting chat moves the gauge, a drop moves the counter
   and logs the `Warn` of rule 5. `[RULE-BRAIN-04]`
9. Docs: `docs/DOMAIN_RULES.md` gains a **Brain — in which order conversations are answered** section with the four
   rules and their pinned cases; the "How to read" KIND list gains `BRAIN`; `docs/ARCHITECTURE.md` § Domain
   Boundaries (the HandlerRunner paragraph) and § Event Flow say "one lane, husband first", § Observability lists
   the two metrics; `docs/RUNTIME.md` lists them too. `docs/CONFIGURATION.md`/`config.json.example` do **not**
   change — the bound is a code default, and a setting arrives with the feature that needs it configurable.

## Design

`HandlerRunner<T>` (`lib/domains/brain/include/brain/handler.hpp`) changes its state, not its contract:

- Today: `std::map<ChatId, std::deque<T>> queues_` + `std::set<ChatId> running_`, one `drain_chat` coroutine per
  chat. Becomes: `bool busy_`; `std::map<ChatId, std::deque<T>> waiting_` (the batch per chat, sorted by
  `message_id`); one `drain_lane()` coroutine while there is work.
- `enqueue`: under `mutex_`, the limits in this order — `max_inflight` (every message, husband included); then, if
  `chat_id` is in `waiting_`, insert into its batch (no size check: the batch is bounded by `max_inflight`); else
  if the chat is not the husband's and the number of waiting *contacts* is `>= max_waiting_chats`, drop with the
  `Warn` of rule 5; else insert a new batch and, if `!busy_`, spawn `drain_lane()`. Priority is applied when the
  lane picks, never at enqueue — the queue is a set of batches, and the tiers are read off it.
- `drain_lane`: `co_await bus_->drain()` (the existing barrier, now process-wide), then loop: under `mutex_`, pick
  the first batch of the husband tier else the first of the other tier (both FIFO by insertion), set `busy_ =
  true`, remove it from `waiting_`; run `handle()` for **every message of the batch in order** (each to
  completion, `--inflight_` each); on `OperationCanceledException` release and leave; on another exception,
  `on_error` and continue with the batch's next; then the next batch. Exit when `waiting_` is empty and `busy_`
  is false.
- `HandlerLimits`: `max_inflight{32}`, `max_waiting_chats{16}`; `max_queue_per_chat` deleted. Every constructor
  call site is updated (one, in `create_orchestrator`'s `add_handler`).
- The priority predicate: `HandlerRunner` takes `std::function<bool(const T&)> priority` (default: never);
  `Orchestrator::add_handler` forwards it; `create_orchestrator` passes
  `[husband = config.husband_user_id](const auto& m) { return m.message.sender_user_id == husband; }` — the
  composition root already owns the config, so no new plumbing crosses a layer. `husband_user_id == 0` means no
  priority, which is the documented "unset" value.
- **Metrics** (decision 3): the runner reports through its injected `ITelemetry` — the gauge after every insert
  and every pick, the counter on each drop with a `DropReason` enum (`lane_full`, `inflight`). Label values are
  enums, per CODING_CONVENTIONS § Metrics.

### Decisions (taken)

1. **The bound counts contacts only; the husband is always admitted.** `max_waiting_chats` is checked when the
   message's chat is not the husband's; his batch is admitted however many contacts wait. The rule exists so that
   he is never the one dropped for a contact's slot. `max_inflight` still bounds the total, husband included, so
   memory stays bounded either way.
2. **A coalesced batch is delivered message by message to `handle()`**, each to completion, in `message_id` order.
   The husband who sends "hi / you there? / hello??" while the bot is busy gets three replies, in order. Merging a
   burst into one prompt and one reply is the Prompt Builder's job and needs the recent-context window; it is
   recorded in `todo/mvp_beta1.md` § Prompt Builder and lands with that phase.
3. **Telemetry lands with the rule**: `brain_waiting_chats` and `brain_messages_dropped_total{reason}`, through
   `core::ITelemetry` with enum label values, documented in RUNTIME.md and ARCHITECTURE § Observability in the
   same commit, as every metric is.

## Out of scope

Merging a burst into one reply (Beta 1, Prompt Builder — see decision 2). A "busy, one moment" auto-reply —
rule 5 says silent. Preemption of an in-flight reply by the husband — rule 3 says never.

## Files

- `lib/domains/brain/include/brain/handler.hpp` — `HandlerLimits`, `HandlerRunner` state, `enqueue`, `drain_lane`,
  the metric calls
- `lib/domains/brain/include/brain/orchestrator.hpp`, `src/orchestrator.cpp` — `add_handler` forwards the
  predicate; `create_orchestrator` fills it
- `lib/core/include/core/telemetry/itelemetry.hpp`, `lib/infra/telemetry/include/telemetry/metrics.hpp`,
  `lib/infra/telemetry/src/metrics.cpp` and their tests — the gauge, the counter, the `DropReason` enum
- `lib/domains/brain/tests/test_orchestrator.cpp` — the inversion (rule 1), coalescing (2), no-preemption (3),
  husband-first (4), the full-queue drop, its log line and the husband's exemption (5), the `max_inflight` drop (6),
  the two metrics (8)
- `scripts/gen_domain_rules.py` — the `BRAIN` rows and the `BRAIN` kind; regenerate `docs/DOMAIN_RULES.md`
- `docs/ARCHITECTURE.md`, `docs/RUNTIME.md`, `todo/mvp_beta1.md`
