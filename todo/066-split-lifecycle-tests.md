# 066 — Split the lifecycle and connection tests, retire the monolith

## Context

Last step of the test split. What remains of `test_tg_channel.cpp` after 062–065 is the lifecycle area: the ordered shutdown, the bounded steps of `stop()`, the terminal events, the receive loop's exception boundary, the start/stop races, the connect windows and the proxy setup. These cases exercise the threads most (two threads plus a prompt thread, races against `start()` and `stop()`), so this is the task of the test chain that runs the sanitizers.

## Scope

Create `tests/test_lifecycle.cpp` (with `StartGate`: stop_accepting ends inbound traffic and keeps the command path; a command just before `stop()` is sent before close and its outcome awaited; a send never answered is abandoned at the deadline; a close never confirmed ends at the deadline; logout and unexpected Closed publish a terminal event once; late auth states after a voluntary stop raise none; a publish the bus refuses is logged and the next update still processed; `receive_failure_limit` failures in a row are terminal once; start opens the client and stop joins the loop; stop without start; repeated start and stop are no-ops; stop during start waits; a failed start leaves a channel stop closes without hanging) and `tests/test_connection.cpp` (with `spend_a_window`: a socket that never reaches ready spends every window then fails terminally; reaching ready reports connected and cancels the deadline; a drop after ready gets the full budget again; updating counts as connected; a configured proxy is added and enabled before auth; without a proxy TDLib's memory is disabled; a proxy TDLib rejects is terminal `config_invalid` with its secret never logged; a socket behind a proxy blames the proxy). Delete `test_tg_channel.cpp` and remove it from `CMakeLists.txt`. Tags: `RULE-CHAT-07` for the no-clock-before-ready case, `RULE-CHAT-09` for the `stop_accepting` case, `RULE-CONTENT-05` and `RULE-CONTENT-07` where they apply.

## Acceptance Criteria

- [ ] `tests/test_lifecycle.cpp` and `tests/test_connection.cpp` exist and `tests/test_tg_channel.cpp` is deleted; `lib/domains/channel_tg/CMakeLists.txt` lists the new sources and no longer names the monolith.
- [ ] Every test `.cpp` of `channel_tg` is at most 500 physical lines; `channel_fixture.hpp` is a header and has no ceiling.
- [ ] Every implemented rule of `docs/DOMAIN_RULES.md` now has at least one Catch2 case tagged with its ID.
- [ ] The ctest list (`-N`) is identical to the pre-split list captured by 062, minus nothing: all 79 cases of the monolith are in the new files.
- [ ] No test changes weaken an assertion, delete a scenario or add a test hook to production code; shared support stays under `tests/`.
- [ ] `make quick DOMAIN=channel_tg PRESET=clang-22-libcxx-debug` passes.
- [ ] `make gate PRESET=clang-22-libcxx-debug` passes.
- [ ] Because the moved cases exercise threaded lifecycle and shutdown, `make asan PRESET=gcc-15-asan` and `make tsan PRESET=gcc-15-tsan` are run and their results recorded; a sanitizer failure caused by the host (the container refusing ASLR) is reported, not treated as a pass.
- [ ] `CMakeLists.txt` changed: `make test PRESET=gcc-15-debug` passes.

## Dependencies

- After 065.

## Deliverable

Seven focused test files and no monolith: every implemented rule tagged, the 79 cases unchanged.
