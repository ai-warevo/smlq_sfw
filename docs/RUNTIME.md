# Runtime

## Command line

| Flag | Effect |
|---|---|
| `--config <path>`, `--config=<path>` | Configuration file; otherwise `SMLQ_CONFIG_PATH`, then `./config.json` |
| `--import-history <path>`, `--import-history=<path>` | Import a Telegram JSON export before the channel starts, then run |
| `-v`, `--version` | Print version and build metadata, then exit `0` |
| `-h`, `--help` | Print usage, then exit `0` |

`--version` and `--help` run before the logger, configuration, or TDLib are touched. They work in an empty directory and without credentials, which is what `make smoke` runs against the installed binary.

`--import-history` is a command, not a background job: the run imports the export it names — after the graph is built
and before anything subscribes — prints one summary record, and then starts the channel as usual
([Memory § History import](MEMORY.md#history-import)). The record carries the source, the file hash, the imported,
skipped and quarantined counts, the committed batches and the elapsed time; a message's text never reaches the log.
The file's content is its identity, so importing the same export twice writes nothing. A path the process cannot read
is refused before TDLib or the channel exists (exit `1`), and a failed import ends the run with exit `3` instead of
starting the bot on a memory the operator believed had imported.

Example output:

```text
smlq_sfw 1.1.0
revision=1a2b3c4
build_type=Debug
compiler=GNU 15.3.0
system=Linux x86_64
```

CMake writes the values into the binary on every build from `VERSION`, the preset, and the checkout. The revision is `git rev-parse --short HEAD`, with `-dirty` while tracked files differ and `unknown` without a Git checkout. The startup record and Telegram session version use the same metadata.

## Exit codes

| Code | Meaning |
|---|---|
| `0` | Requested shutdown by SIGINT/SIGTERM, `--version`, or `--help` |
| `1` | Configuration error, inability to bind `metrics_bind`, libcurl failing to initialise, or `--import-history` without a path or with a file it cannot read |
| `2` | Telegram channel terminated on its own, TDLib rejected the configured proxy/session, receive failures reached their limit, or Telegram remained unreachable for the configured connection budget |
| `3` | Startup failure such as an unwritable TDLib path or a conversation database that cannot be opened or migrated, a failed `--import-history` import, or an unexpected exception |

A non-zero exit allows Compose restart policies and supervisors to take over.

## Health endpoint

The service exposes HTTP on `metrics_bind`.

| Path | Content |
|---|---|
| `/health` | `tg_health_authorized`, `tg_health_connected`, `tg_health_uptime_seconds`, `tg_health_last_received_timestamp_seconds`, `tg_health_last_sent_timestamp_seconds`, and `llm_health_last_ok_timestamp_seconds` |
| `/metrics` | Health gauges, the received/sent counters, the `tg_message_processing_seconds` and `llm_generation_latency_seconds` histograms, `llm_requests_total` by outcome, the brain lane's `brain_waiting_chats` gauge and `brain_messages_dropped_total` counter, the conversation store's `memory_save_total` / `memory_read_total` / `memory_delete_total` counters with `sqlite_errors_total{kind}`, Recall's `embedding_requests_total` counter with the `memory_search_latency_seconds` and `memory_search_hits` histograms, the facts' `facts_written_total`, `facts_rejected_total` and `facts_used_total` counters, and History import's `history_import_records_total{status}` and `history_import_batches_total` counters |

Health timestamps are Unix seconds and use `0` before the first event. Status labels are fixed enums; chat and user ids never become labels.

`llm_requests_total{status}` counts every chat completion once — `ok`, or the error code it failed with (`unavailable`, `timeout`, `rate_limited`, `invalid_response`; the same word as the `brain: llm failed` log line). A fallback reply is therefore a `tg_messages_sent_total{status="ok"}` **and** an `llm_requests_total{status!="ok"}`: the sent counter alone cannot tell a generated answer from the canned one. `llm_health_last_ok_timestamp_seconds` is informational only: the Compose health check does not read it, because a failed generation degrades to the fallback reply and an unreachable model must not restart the bot.

`memory_save_total`, `memory_read_total` and `memory_delete_total` count conversation-store calls by outcome
(`status="ok|error"`), and `sqlite_errors_total{kind="busy|schema|query"}` counts SQLite refusals. A failed write is
one `Error` line and one counter and never drops a reply; a database that cannot be opened or migrated fails the
start with exit `3` instead of running without memory ([Memory § Failures](MEMORY.md#failures)).

`embedding_requests_total{status}` counts embedding calls (`ok`, `error`, or `dimension_mismatch` for a server whose
vector size is not `llm.embedding_dimension`); `memory_search_latency_seconds` is the bounded store search alone and
`memory_search_hits` is a histogram of the hits one successful search returned. None of them can fail a reply: a
missed embedding or search lowers the answer's recall and is one `Warn` ([Memory § Recall](MEMORY.md#recall)).

`facts_written_total` counts the facts the extraction stored, one increment each; `facts_rejected_total` counts the
extractions that stored nothing — a call that failed or an answer the schema refused — so a model that answers the
extraction badly is visible without the log; `facts_used_total` counts the facts that reached a reply prompt, after the
section's cut, so a floor set too high or a budget too small shows as a counter that stays flat while the store fills.
None is labelled: a fact's chat and key stay out of the metric set, and the reply's `llm_requests_total` and
`llm_generation_latency_seconds` do not include the extra call ([Memory § Facts](MEMORY.md#facts)).

`history_import_records_total{status}` counts the export's records by what became of them — `imported` (the store holds
its row now), `skipped` (a service message, or a media message with no text) or `quarantined` (malformed, logged with
its record key and reason and left out) — and `history_import_batches_total` counts the committed batches of 500, one
transaction and its cursor each. They exist only while an import runs, which is a command before the channel
starts, so the counters of the current process answer "what did this run do" and nothing more.

`brain_waiting_chats` is how many chats wait for Brain's one attention lane — one per batch, so a burst in one chat still reads `1`. `brain_messages_dropped_total{reason}` counts what the lane refused: `lane_full` (16 chats already wait and the sender is not the husband) or `inflight` (32 messages are already held). Each drop is one `Warn` with the message's `trace_id` and `chat_id`, and nothing is sent to that chat — no fallback, no "busy" text ([DOMAIN_RULES § Brain](DOMAIN_RULES.md#brain--in-which-order-conversations-are-answered)).

`/health` always returns HTTP 200, so a deployment check must inspect both gauges:

```bash
curl -fsS http://127.0.0.1:9090/health \
  | grep -c -x -e 'tg_health_authorized 1' -e 'tg_health_connected 1' \
  | grep -qx 2
```

An authorized cached session can still be stuck in `connecting` when Telegram is blocked. `tg_health_connected` turns on only after TDLib reports `connectionStateReady`; if it does not arrive within `telegram.connect_timeout_sec`, the channel terminates with exit `2` and an operator action in the log.

The endpoint is unauthenticated. Keep `metrics_bind` on loopback unless a protected network needs scraping — the Compose `observability` profile is that case: its Prometheus reaches the bot over `smlq-net`, which needs `0.0.0.0:9090` ([DOCKER § Observability profile](DOCKER.md#observability-profile)). To expose it from the development Compose container, set `metrics_bind` to `0.0.0.0:9090`; `docker/compose.local.yml` publishes it only on `127.0.0.1:9090`.

See [Configuration](CONFIGURATION.md) for all settings and [Deployment](DEPLOYMENT.md) for the Compose health-check policy.
