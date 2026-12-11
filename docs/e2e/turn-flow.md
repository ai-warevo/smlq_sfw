# Turn flow

Brain's one attention lane: at most one turn at a time, one coalesced batch per `(chat_id, trigger)`, the husband's
batch first, and the two bounds that cap what a runner holds. It also pins the two other turn producers — Initiative's
proactive tick and Presence's deferred queue — and what each of their refusals is counted as. The documented bounds
stand unless a Setup overrides them: `HandlerLimits{max_inflight = 32, max_waiting_chats = 16}`.

**Sources:** [DOMAIN_RULES § Brain](../DOMAIN_RULES.md#brain--in-which-order-conversations-are-answered), [RUNTIME § Health endpoint](../RUNTIME.md#health-endpoint), [EVENT_FLOW § The proactive turn](../EVENT_FLOW.md#the-proactive-turn), [§ The deferred turn](../EVENT_FLOW.md#the-deferred-turn), [CONFIGURATION § Keys](../CONFIGURATION.md#keys).

### E2E-BRAIN-01 — one lane: a waiting batch, no preemption, one new entry per chat
- **Tag:** [auto-e2e] · drive=graph · source: [RULE-BRAIN-01](../DOMAIN_RULES.md#brain--in-which-order-conversations-are-answered),
  [RULE-BRAIN-02](../DOMAIN_RULES.md#brain--in-which-order-conversations-are-answered)
- **Setup:** `telegram.husband_user_id=10`; users 7 and 10 admitted in their own chats; `brain::TurnHandler` is the
  running handler, its `ILLMClient` double answering `ok` and holding every generation until the runner releases it;
  `facts.enabled=false`; `telegram.outbound_rate.burst=100`, `telegram.message_rate.burst=100`; clock starts at `t0`.
- **Action:** contact 7 sends id 101 into chat 7 at `t0`; at `t0+1s` the husband sends id 201 into chat 10, and ids
  202–203 follow at `t0+2s`; the runner releases chat 7's generation at `t0+3s` and every later one as it arrives.
- **Assert:**
  - metrics: `brain_waiting_chats` == 1 between `t0+1s` and chat 7's reply — chat 10's three messages are one batch
  - reply: chat 7's message comes before chat 10's: nothing preempted the running turn, priority reorders only the queue
  - action: the fake `ITdClient` request log holds chat 10's first `viewMessages` only after chat 7's `sendMessage`
  - reply: chat 10 receives exactly two messages — ids 202–203 arrived while its own batch was being handled, and
    however many of them arrive they open one new entry

### E2E-BRAIN-02 — a burst is handed over once, and its messages are taken in id order
- **Tag:** [auto-e2e] · drive=graph · source: [RULE-BRAIN-02](../DOMAIN_RULES.md#brain--in-which-order-conversations-are-answered)
- **Setup:** `telegram.husband_user_id=10`, contact 7 admitted in his own chat; `brain::TurnHandler` with an
  `ILLMClient` double answering `ok`; `facts.enabled=false`; `logging.level=DEBUG`; clock starts at `t0`; the chat's
  waiting entry exists before the runner lets the lane drain.
- **Action:** at `t0` the run delivers ids 103, 101 and 102 of chat 7 in that arrival order while chat 8's turn holds
  the lane, and releases the handler afterwards.
- **Assert:**
  - reply: exactly one message in chat 7 — the burst is handed to the handler once
  - metrics: `llm_requests_total{status="ok"}` += 1 — one generation for the whole burst
  - trace: the turn's journal holds one `model_turn` step
  - action: the fake `ITdClient` request log holds `viewMessages` for ids 101, 102 and 103 — every message of the burst
    was accepted, and the batch the handler was handed orders them by `message_id`, not by arrival

### E2E-BRAIN-03 — the husband's batch leaves first and is never dropped for a full lane
- **Tag:** [auto-e2e] · drive=graph · source: [RULE-BRAIN-03](../DOMAIN_RULES.md#brain--in-which-order-conversations-are-answered),
  [RULE-BRAIN-04](../DOMAIN_RULES.md#brain--in-which-order-conversations-are-answered)
- **Setup:** `telegram.husband_user_id=10`; users 7 and 2001…2016 admitted, each in a chat of its own id;
  `HandlerLimits{max_inflight = 32, max_waiting_chats = 16}` stand; `brain::TurnHandler` with a double holding every
  generation until released; `facts.enabled=false`; clock starts at `t0`.
- **Action:** contact 7 sends id 101 into chat 7 at `t0`; at `t0+1s` one message arrives in each of chats 2001…2016; at
  `t0+2s` the husband sends id 900 into chat 10; the runner then releases generations one at a time.
- **Assert:**
  - metrics: `brain_messages_dropped_total{reason="lane_full"}` == 0 — the husband's batch was admitted over a full lane
  - log: no `Warn` line `brain: message dropped trace_id={t} chat_id=10 — waiting queue full`
  - reply: chat 10's message is the first sent after chat 7's, before any of chats 2001…2016 ✓ — two tiers, FIFO within each
  - metrics: `brain_waiting_chats` == 16 at `t0+2s`, the bound the contacts filled

### E2E-BRAIN-04 — a 17th waiting chat is dropped whole, and `husband_user_id=0` matches nobody
- **Tag:** [auto-e2e] · drive=graph · source: [RULE-BRAIN-03](../DOMAIN_RULES.md#brain--in-which-order-conversations-are-answered),
  [RULE-BRAIN-04](../DOMAIN_RULES.md#brain--in-which-order-conversations-are-answered)
- **Setup:** `telegram.husband_user_id=0` — the documented unset value, so no sender is the husband and user 10 is just
  another contact; users 7 and 2001…2016 and 10 admitted, each in a chat of its own id; the documented
  `HandlerLimits{max_inflight = 32, max_waiting_chats = 16}`; `brain::TurnHandler` with a double holding every
  generation until released; `facts.enabled=false`; clock starts at `t0`.
- **Action:** contact 7 sends id 101 into chat 7 at `t0`; at `t0+1s` one message arrives in each of chats 2001…2016; at
  `t0+2s` user 10 sends id 900 into chat 10.
- **Assert:**
  - log: one `Warn` line `brain: message dropped trace_id={t} chat_id=10 — waiting queue full` — the dropped message's
    own trace and chat, at `Warn`
  - metrics: `brain_messages_dropped_total{reason="lane_full"}` += 1
  - reply: no message ever reaches chat 10 — nothing is sent to a dropped chat, no fallback and no busy text
  - reply: chats 2001…2016 are answered in arrival order — the runner infers nothing from an id

### E2E-BRAIN-05 — a message past `max_inflight` is dropped as `inflight`
- **Tag:** [auto-e2e] · drive=graph · source: [RULE-BRAIN-04](../DOMAIN_RULES.md#brain--in-which-order-conversations-are-answered)
- **Setup:** `telegram.husband_user_id=10`; contact 7 admitted in chat 7; the documented
  `HandlerLimits{max_inflight = 32, max_waiting_chats = 16}`; `brain::TurnHandler` with an `ILLMClient` double holding
  every generation until released; `facts.enabled=false`; clock starts at `t0`.
- **Action:** at `t0` contact 7 sends ids 101–133 into chat 7 — 33 messages, one chat, one waiting entry.
- **Assert:**
  - log: one `Warn` line `brain: message dropped trace_id={t} chat_id=7 — process-wide limit` — the message over the 32
    the runner holds
  - metrics: `brain_messages_dropped_total{reason="inflight"}` += 1; `brain_messages_dropped_total{reason="lane_full"}` == 0
  - metrics: `brain_waiting_chats` == 1 — one chat is one batch, so only the process-wide bound refused anything
  - action: the fake `ITdClient` request log holds 32 `viewMessages` for chat 7 and none naming id 133

### E2E-BRAIN-06 — a proactive tick is suppressed as `disabled` while the switch is off
- **Tag:** [auto-e2e] · drive=graph · source: [RULE-BRAIN-01](../DOMAIN_RULES.md#brain--in-which-order-conversations-are-answered),
  [RUNTIME § Health endpoint](../RUNTIME.md#health-endpoint), [CONFIGURATION § Keys](../CONFIGURATION.md#keys)
- **Setup:** `proactive.enabled=false` (the default); `logging.level=DEBUG`; `telegram.husband_user_id=10`; the host's
  local zone is the window's, `quiet_hours.start=22:00`, `quiet_hours.end=08:00`, and the injected clock starts at
  `t0 = 12:00` local; `brain::ProactiveEngine` runs with its 60 s tick.
- **Action:** the runner advances the clock to `t0+60s` — one tick.
- **Assert:**
  - metrics: `proactive_attempts_total` += 1 — the tick still asked the policy
  - metrics: `proactive_suppressed_total{reason="disabled"}` += 1; `proactive_sent_total` == 0
  - log: one `Debug` line naming the reason `disabled` with its `trace_id` and chat 10
  - reply: nothing reaches chat 10

### E2E-BRAIN-07 — a proactive tick is suppressed as `quiet_hours` inside the night
- **Tag:** [auto-e2e] · drive=graph · source: [CONFIGURATION § Keys](../CONFIGURATION.md#keys),
  [RUNTIME § Health endpoint](../RUNTIME.md#health-endpoint)
- **Setup:** `proactive.enabled=true`; `quiet_hours.start=22:00`, `quiet_hours.end=08:00` (the defaults, half-open);
  `proactive.cooldown_hours=6`; `logging.level=DEBUG`; `telegram.husband_user_id=10`; the injected clock starts at
  `t0 = 23:00` local; `brain::ProactiveEngine` and its 60 s tick run.
- **Action:** the runner advances the clock to `t0+60s` — one tick inside the window.
- **Assert:**
  - metrics: `proactive_attempts_total` += 1; `proactive_suppressed_total{reason="quiet_hours"}` += 1;
    `proactive_sent_total` == 0
  - log: one `Debug` line naming the reason `quiet_hours` with its `trace_id` and chat 10
  - reply: nothing reaches chat 10

### E2E-BRAIN-08 — a proactive tick is suppressed as `daily_budget` past the day's bound
- **Tag:** [auto-e2e] · drive=graph · source: [CONFIGURATION § Keys](../CONFIGURATION.md#keys),
  [RUNTIME § Health endpoint](../RUNTIME.md#health-endpoint)
- **Setup:** `proactive.enabled=true`, `proactive.cooldown_hours=0` (no cooldown), `proactive.daily_budget=2`;
  `telegram.husband_user_id=10`; `presence.chatting_window_min=10` and the store holds no message from user 10, so the
  chat is `idle`; `brain::ProactiveEngine` and its 60 s tick run; `brain::TurnHandler` with an `ILLMClient` double
  answering `ok` with a distinct text each call; `facts.enabled=false`; `logging.level=DEBUG`; clock starts at
  `t0 = 12:00` local.
- **Action:** the runner advances the clock to `t0+60s`, `t0+120s` and `t0+180s` — three ticks in one local day.
- **Assert:**
  - metrics: `proactive_attempts_total` += 3; `proactive_sent_total` += 2;
    `proactive_suppressed_total{reason="daily_budget"}` += 1
  - log: one `Debug` line naming the reason `daily_budget` with its `trace_id` and chat 10
  - reply: chat 10 receives two messages in the run
  - metrics: `activity_state_total{state="idle"}` += 3 — the turn's gate read the same engine each time

### E2E-BRAIN-09 — the turn's gate suppresses a proactive occurrence as `activity`
- **Tag:** [auto-e2e] · drive=graph · source: [RULE-BRAIN-01](../DOMAIN_RULES.md#brain--in-which-order-conversations-are-answered),
  [CONFIGURATION § Keys](../CONFIGURATION.md#keys), [RUNTIME § Health endpoint](../RUNTIME.md#health-endpoint)
- **Setup:** `proactive.enabled=true`, `proactive.cooldown_hours=6`, `proactive.daily_budget=2`;
  `presence.chatting_window_min=10`; `telegram.husband_user_id=10`; the conversation store is seeded with user 10's
  message in chat 10 dated `t0-5min`, so the engine answers `chatting`; `brain::ProactiveEngine` and its 60 s tick run;
  `brain::TurnHandler` with an `ILLMClient` double answering `ok`; `logging.level=DEBUG`; clock starts at `t0 = 12:00`
  local.
- **Action:** the runner advances the clock to `t0+60s` — one tick.
- **Assert:**
  - metrics: `proactive_attempts_total` += 1; `proactive_suppressed_total{reason="activity"}` += 1;
    `proactive_sent_total` == 0; `activity_state_total{state="chatting"}` += 1
  - log: one `Debug` line naming the reason `activity` with its `trace_id` and chat 10
  - action: the fake `ITdClient` request log holds no `setChatTyping` for chat 10 — suppressed before anything is shown
  - trace: the journal holds no `model_turn` step — no generation was asked

### E2E-BRAIN-10 — an allowed tick sends, and its batch is never merged with an inbound one
- **Tag:** [auto-e2e] · drive=graph · source: [RULE-BRAIN-01](../DOMAIN_RULES.md#brain--in-which-order-conversations-are-answered),
  [RUNTIME § Health endpoint](../RUNTIME.md#health-endpoint), [CONFIGURATION § Keys](../CONFIGURATION.md#keys)
- **Setup:** `proactive.enabled=true`, `proactive.cooldown_hours=6`, `proactive.daily_budget=2`;
  `telegram.husband_user_id=10`; users 7 and 8 admitted in chats 7 and 8, and the store holds no message in chat 10, so
  its state is `idle`; `brain::ProactiveEngine` with its 60 s tick; `brain::TurnHandler` with an `ILLMClient` double
  that holds chat 8's generation until released and then answers `ok` with the text `буквы`; `facts.enabled=false`;
  `logging.level=DEBUG`; clock starts at `t0 = 12:00` local.
- **Action:** at `t0` contact 8 sends id 301 into chat 8; at `t0+1s` contact 7 sends id 101 into chat 7; the runner
  advances the clock to `t0+60s` — one tick — and releases the held generation.
- **Assert:**
  - metrics: `brain_waiting_chats` == 2 — chat 7's inbound batch and chat 10's proactive batch, one per `(chat_id, trigger)`
  - metrics: `proactive_attempts_total` += 1; `proactive_sent_total` += 1
  - log: one `Info` line for the allowed tick naming the due time, and one `Info` line for the sent one carrying the trace
  - log: no record at any level contains the generated text `буквы`
  - reply: chat 10 receives exactly one message, and the two inbound chats one each — the proactive turn is its own batch

### E2E-BRAIN-11 — a sleeping burst is stored, one row per message, and answers nothing
- **Tag:** [auto-e2e] · drive=graph · source: [RULE-BRAIN-05](../DOMAIN_RULES.md#brain--in-which-order-conversations-are-answered),
  [EVENT_FLOW § The deferred turn](../EVENT_FLOW.md#the-deferred-turn)
- **Setup:** `presence.defer_replies=true`; `quiet_hours.start=22:00`, `quiet_hours.end=08:00`; the injected clock
  starts at `t0 = 23:00` local, inside the window; `telegram.husband_user_id=10` with user 10 admitted;
  `brain::TurnHandler` with an `ILLMClient` double that would answer `ok`; `facts.enabled=false`; temp-file store.
- **Action:** the husband sends ids 901–903 into chat 10 at `t0`.
- **Assert:**
  - db: exactly 3 rows in `deferred_turns` where `chat_id=10` — one per message of the burst
  - reply: no message ever reaches chat 10 in this run
  - action: the fake `ITdClient` request log holds no `setChatTyping` and no `sendMessage`
  - metrics: `turn_deferred_total{status="scheduled"}` += 3; `activity_state_total{state="sleeping"}` += 1
  - trace: the journal holds no `model_turn` step

### E2E-BRAIN-12 — the first tick after the window resumes once and drops a stale and an old row
- **Tag:** [auto-e2e] · drive=graph · source: [RULE-BRAIN-05](../DOMAIN_RULES.md#brain--in-which-order-conversations-are-answered),
  [EVENT_FLOW § The deferred turn](../EVENT_FLOW.md#the-deferred-turn), [CONFIGURATION § Keys](../CONFIGURATION.md#keys)
- **Setup:** `presence.defer_replies=true`, `presence.deferred_max_age_hours=8`; `quiet_hours.start=22:00`,
  `quiet_hours.end=08:00`; users 10, 20 and 30 admitted in chats of those ids; the clock starts at `22:00` local and a
  message was stored for chat 30 then, and for chats 10 and 20 at `01:00`; the store's newest message for chat 20 is a
  seeded one dated `07:30`, newer than its queued row; `brain::DeferredTurnScheduler` runs with its 60 s tick;
  `brain::TurnHandler` with an `ILLMClient` double answering `ok`; `facts.enabled=false`; `logging.level=DEBUG`.
- **Action:** the runner advances the clock to `08:01` local — the first tick after the window ends at `08:00`.
- **Assert:**
  - reply: chat 10 receives exactly one message in the whole run, and chats 20 and 30 none
  - db: no row remains in `deferred_turns` where `chat_id=10`, `chat_id=20` or `chat_id=30` — deleted before the publish
  - metrics: `turn_deferred_total{status="resumed"}` += 1; `turn_deferred_total{status="superseded"}` += 1;
    `turn_deferred_total{status="expired"}` += 1; `deferred_turns_pending` == 0
  - log: one `Info` line naming the resumed turn's trace, chat and due time
  - log: two `Debug` lines naming the trace, chat and due time of the superseded and the expired row

### E2E-BRAIN-13 — a schedule that cannot be made answers the message now
- **Tag:** [auto-e2e] · drive=graph · source: [RULE-BRAIN-05](../DOMAIN_RULES.md#brain--in-which-order-conversations-are-answered),
  [EVENT_FLOW § The deferred turn](../EVENT_FLOW.md#the-deferred-turn)
- **Setup:** `presence.defer_replies=true`; `quiet_hours.start=22:00`, `quiet_hours.end=08:00`; the clock starts at
  `t0 = 23:00` local; `telegram.husband_user_id=10`; the run's store is scripted to refuse the `deferred_turns` insert
  and to answer every other call normally; `brain::TurnHandler` with an `ILLMClient` double answering `ok`;
  `facts.enabled=false`.
- **Action:** the husband sends id 901 into chat 10 at `t0`.
- **Assert:**
  - reply: chat 10 receives one message — the queue changes when a reply is written, never whether
  - log: exactly one `Warn` line for that turn
  - metrics: `turn_deferred_total{status="failed"}` += 1; `turn_deferred_total{status="scheduled"}` == 0
  - db: no row in `deferred_turns` where `chat_id=10`
