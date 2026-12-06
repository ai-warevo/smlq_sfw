# Runtime

## Command line

| Flag | Effect |
|---|---|
| `--config <path>`, `--config=<path>` | Configuration file; otherwise `SMLQ_CONFIG_PATH`, then `./config.json` |
| `-v`, `--version` | Print version and build metadata, then exit `0` |
| `-h`, `--help` | Print usage, then exit `0` |

`--version` and `--help` run before the logger, configuration, or TDLib are touched. They work in an empty directory and without credentials, which is what `make smoke` runs against the installed binary.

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
| `1` | Configuration error, inability to bind `metrics_bind`, or libcurl failing to initialise |
| `2` | Telegram channel terminated on its own, TDLib rejected the configured proxy/session, receive failures reached their limit, or Telegram remained unreachable for the configured connection budget |
| `3` | Startup failure such as an unwritable TDLib path, or an unexpected exception |

A non-zero exit allows Compose restart policies and supervisors to take over.

## Health endpoint

The service exposes HTTP on `metrics_bind`.

| Path | Content |
|---|---|
| `/health` | `tg_health_authorized`, `tg_health_connected`, `tg_health_uptime_seconds`, `tg_health_last_received_timestamp_seconds`, and `tg_health_last_sent_timestamp_seconds` |
| `/metrics` | Health gauges plus received/sent counters and `tg_message_processing_seconds` histogram |

Health timestamps are Unix seconds and use `0` before the first event. Status labels are fixed enums; chat and user ids never become labels.

`/health` always returns HTTP 200, so a deployment check must inspect both gauges:

```bash
curl -fsS http://127.0.0.1:9090/health \
  | grep -c -x -e 'tg_health_authorized 1' -e 'tg_health_connected 1' \
  | grep -qx 2
```

An authorized cached session can still be stuck in `connecting` when Telegram is blocked. `tg_health_connected` turns on only after TDLib reports `connectionStateReady`; if it does not arrive within `telegram.connect_timeout_sec`, the channel terminates with exit `2` and an operator action in the log.

The endpoint is unauthenticated. Keep `metrics_bind` on loopback unless a protected network needs scraping. To expose it from the development Compose container, set `metrics_bind` to `0.0.0.0:9090`; `docker/compose.dev.yml` publishes it only on `127.0.0.1:9090`.

See [Configuration](CONFIGURATION.md) for all settings and [Deployment](DEPLOYMENT.md) for the Compose health-check policy.
