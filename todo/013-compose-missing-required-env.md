# 013 — Compose does not pass `TG_HUSBAND_ID` or `LOG_LEVEL` to the container

- **Priority:** High
- **Category:** Deployment / Configuration

## Affected files & line numbers

- `compose.yml:3-16` — the `x-smlq-environment` anchor lists every documented variable except `TG_HUSBAND_ID` and `LOG_LEVEL`.
- `compose.yml:29` — the service uses only that anchor; there is no `env_file`.
- `compose.dev.yml:11-14` — the dev override does not add them either.
- `.env.example:10,16`, `README.md:71,73` — both variables are documented as supported.
- `app/src/app.cpp:40,65` — where the process reads them.

## Problem

Compose substitutes `.env` values only where a `${VAR}` reference exists. Because the anchor has no entry for `TG_HUSBAND_ID` and `LOG_LEVEL`, the container never receives them, whatever `.env` contains. `TG_API_ID` and `TG_API_HASH` use `${VAR:-}`, so a missing value is passed as an empty string instead of failing.

## Risk

In every Compose deployment the owner id is `0`: the owner is not on the allowlist and, with an empty contact list, the filter is fully open (task 001). The log level cannot be raised for diagnosis.

## Acceptance Criteria

- [ ] `TG_HUSBAND_ID` and `LOG_LEVEL` are part of the service environment.
- [ ] Mandatory variables use the required form (`${TG_API_ID:?set TG_API_ID}`, same for `TG_API_HASH` and `TG_HUSBAND_ID`) so `docker compose config` fails when they are absent.
- [ ] `docker compose config` output shows all variables listed in the `README.md` configuration table, or the table is reduced to what the process reads (task 033).
