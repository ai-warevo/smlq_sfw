# Task 02 — OVERVIEW

## Goal
Integrate sibling coroutine and Event Bus libraries.

## Status
- [x] Completed (40a41b5)

## Plan
- Add `../tpl` then `../tobus` to existing CMake graph.
- Verify real link targets and run build/tests.

## Dependencies
- Depends on Task 01.
- Blocks Task 03.

## Scope
Only CMake and dependency wiring; preserve `app/` + `lib/<domain>/`.
