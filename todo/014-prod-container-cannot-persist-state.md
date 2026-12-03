# 014 — Production image and Compose files disagree on writable paths

- **Priority:** High
- **Category:** Deployment / Data persistence

> Derived from reading the Dockerfile, Compose files, and sources; not reproduced by running the containers.

## Affected files & line numbers

- `docker/Dockerfile.prod:13-14` — creates `/app/tdlib_db` and `/app/userdata`, owned by `smlq` (uid 10001).
- `docker/Dockerfile.prod:19-24` — `WORKDIR /app`, `USER smlq`, `VOLUME /app/tdlib_db`, `VOLUME /app/userdata`.
- `compose.yml:8` — `TDLIB_DATABASE_DIR` defaults to `/var/lib/smlq/tdlib_db`.
- `compose.yml:30-33` — named volumes mounted at `/var/lib/smlq`, `/var/lib/smlq/db`, `/var/lib/smlq/models`.
- `compose.prod.yml:5-12` — `read_only: true`, tmpfs only for `/tmp` and `/var/run`.
- `lib/core/include/core/config.hpp:22`, `app/src/app.cpp:64` — default TDLib path `data/tdlib_db`, relative to the working directory.
- `lib/telemetry/src/logger.cpp:42` — the log file `smlq_sfw.log` is opened in the working directory.
- `lib/channel_tg/src/tg_channel.cpp:81` — `create_directories` on the TDLib path.

## Problem

1. Under Compose the session directory is `/var/lib/smlq/tdlib_db`. That path does not exist in the image, so the named volume is created owned by root; uid 10001 cannot create the subdirectory, `create_directories` throws, and start-up fails (with exit code 0, task 009).
2. Without `TDLIB_DATABASE_DIR` (plain `docker run`) the session is written to `/app/data/tdlib_db`, which is not one of the declared volumes: the Telegram session is lost when the container is recreated and the QR login must be repeated.
3. With `compose.prod.yml` the root filesystem is read-only, so opening `smlq_sfw.log` in `/app` throws inside `Logger::Init` and the process terminates before logging anything.

## Risk

The published image cannot run under the published Compose files; where it does run, the session — the one piece of state that requires a human to recreate — is not persisted.

## Acceptance Criteria

- [ ] One canonical state root (`/var/lib/smlq`) is created in the image, owned by uid 10001 with mode 0700, and declared as the volume; the stale `/app/tdlib_db` and `/app/userdata` volumes are removed.
- [ ] The image sets `TDLIB_DATABASE_DIR` so that the default path is inside the volume.
- [ ] The log file location is configurable and the container default is either stdout only or a path under a writable mount (task 027).
- [ ] A CI smoke job runs the image with `--read-only` and fresh named volumes and asserts that the process reaches configuration validation and exits with the documented code, without permission errors.
