# 026 — Phone-number login is documented but cannot be reached

- **Priority:** Medium
- **Category:** Functionality gap / Dead code

## Affected files & line numbers

- `lib/channel_tg/src/tg_channel.cpp:225-229` — `authorizationStateWaitPhoneNumber` always requests a QR code; the comment promises a phone fallback.
- `lib/channel_tg/src/tg_channel.cpp:239-242`, `:276-283` — `WaitCode` handling, reachable only after `setAuthenticationPhoneNumber`, which is never sent.
- `lib/core/include/core/config.hpp:21` — `TelegramConfig::phone` is never read or written.
- `app/src/app.cpp:61-65` — no phone variable is loaded.
- `docs/mvp_infra.md:99` (`TG_PHONE_NUMBER`), `docs/mvp_alpha1.md:19,79`, `docs/PROJECT_CONTEXT.md:65` — phone/SMS login is part of the Alpha 1 contract.

## Problem

The only implemented login is QR. QR login needs a terminal that can show the code and a second device at hand, which is the hard case for the headless container deployment. The code path for SMS codes exists but is unreachable, and its configuration field is dead.

## Risk

Headless deployments cannot authenticate; dead code and dead configuration suggest a capability that is absent.

## Acceptance Criteria

- [ ] One of the following is implemented and documented:
  - `TG_PHONE_NUMBER` is read and validated; when set, `setAuthenticationPhoneNumber` is sent on `WaitPhoneNumber` and the code/password flow completes through the input provider of task 010; when unset, QR is used; or
  - phone login is removed: `TelegramConfig::phone`, the `WaitCode` branch, and the documentation references are deleted.
- [ ] For the first option, tests drive `WaitPhoneNumber → WaitCode → WaitPassword → Ready` with a fake client and provider.
