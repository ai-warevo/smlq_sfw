# 072 — Move the prompt thread into a PromptThread unit

## Context

`TgChannel` owns a lazily started prompt thread: `request_prompt()` (receive thread) records one pending credential and wakes the thread; `prompt_loop()` waits on `prompt_cv_` and runs `run_prompt()` without the mutex, which calls the injected `auth_input_fn` with the thread's stop token, sends the checked code or password through the tracked request path, or fails closed when no credential came (`no … entered — complete the first login interactively`); `secure_clear` zeroes the buffer; `stop_prompt_thread()` is idempotent and joins without holding the mutex.

The thread, its mutex, cv, stop source and pending slot are one cohesive unit whose only inputs are the credential kind and a way to hand a value back. The channel keeps every decision (what request to send, what a missing credential means) behind a single seam.

## Scope

Extract to `lib/domains/channel_tg/src/`:
- `prompt_thread.{hpp,cpp}` — `class PromptThread` constructed with the `auth_input_fn`; `request(AuthCredential)` (one pending prompt, the "already pending" `Warn` kept word for word), `stop()` (idempotent, bounded: requests stop, notifies, joins without the mutex held); private `loop()`, `run()` and the verbatim `secure_clear`.
- One seam, a `std::function<void(std::optional<std::string> value)>` the channel supplies per request: with a value it sends `checkAuthenticationCode` / `checkAuthenticationPassword` through `send_tracked_request`, without one it runs the fail-closed path (`mark_authorized(false)` + `report_terminal(channel_auth_fail, …)`).

The credential never reaches the log; the value is zeroed after the seam returns, as today.

## Acceptance Criteria

- [ ] The pair exists under `src/`, with a hand-written include guard and a one-line responsibility comment.
- [ ] `tg_channel.cpp` no longer has `prompt_thread_`, `prompt_mutex_`, `prompt_cv_`, `pending_prompt_`, `prompt_stop_`, `prompt_loop`, `run_prompt` or `stop_prompt_thread`; the log lines `auth — prompt for … already pending`, `auth — … submitted`, `auth — input unavailable`, `auth input for … threw` and `no … entered` are byte-identical to before the change.
- [ ] The 79 integration cases are unchanged and pass, including `stop() during a pending prompt is bounded and not an error`.
- [ ] `lib/domains/channel_tg/CMakeLists.txt` lists the new sources with the dependency boundaries intact.
- [ ] `make quick DOMAIN=channel_tg PRESET=clang-22-libcxx-debug` passes.
- [ ] `make gate PRESET=clang-22-libcxx-debug` passes.
- [ ] A thread, a mutex and shutdown order are moved: `make asan PRESET=gcc-15-asan` and `make tsan PRESET=gcc-15-tsan` are run and their results recorded; a host-caused failure is reported, not treated as a pass.
- [ ] CMake and `.cpp` changed: `make test PRESET=gcc-15-debug` passes.

## Dependencies

- After 071.

## Deliverable

`PromptThread` as a private unit owning its thread and its shutdown, and the channel keeping the decisions behind one seam.
