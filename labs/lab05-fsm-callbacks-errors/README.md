# Lab 05 - FSM, callbacks and error handling

**Theme:** stability (fail-safe design, error propagation), memory (const tables, no heap), performance (O(1) dispatch).

## Goals
- Build a table-driven state machine: `table[state][event] -> {action callback, next state}`.
- Use function-pointer tables instead of nested `switch` ladders; keep the table in `const` (flash).
- Follow one error convention: `status_t` enum of negative codes, every function returns a status.
- Queue events (small ring buffer, power-of-two size) and survive overflow without blocking.
- Detect illegal transitions, stuck states (state timeout) and a hung main loop (watchdog) and fall back to a safe state.
- Recover from the safe state in a controlled way (`EV_RESET` + self test).

## Files
- `include/status.h`: error codes and `status_str()`.
- `include/fsm.h`, `src/fsm.c`: generic engine (queue, dispatch, tick, watchdog, `fsm_force_safe`).
- `include/door_lock.h`, `src/door_lock.c`: door-lock controller (table, action callbacks, safe-state hook).
- `src/main.c`: eight scripted scenarios that check the final state of each one.

## Build, run, debug
Run from the repository root `D:\EmbeddedCCPlusPractise` (where `CMakePresets.json` lives), not from this lab folder.
```powershell
cd D:\EmbeddedCCPlusPractise
cmake --preset debug
cmake --build --preset debug --target lab05_fsm_callbacks_errors
.\build\debug\labs\lab05-fsm-callbacks-errors\lab05_fsm_callbacks_errors.exe
```
In VS Code: select the `lab05_fsm_callbacks_errors` launch target in CMake Tools, then run **Debug CMake lab target (gdb)** (F5).
Set a breakpoint in `fsm_dispatch_one` and watch `*t`, `fsm->state`, `fsm->head`, `fsm->tail`.

## Assert vs recover
- `assert` (or `_Static_assert`) is for **programmer errors** that must never happen in a correct build: wrong table dimensions, a `NULL` callback in a mandatory slot. It documents the contract and is compiled out with `NDEBUG`.
- **Recover** from anything that can happen in the field with correct code: bad input, timeouts, peripheral failures, queue overflow, a corrupted state byte (EMI, bit flip, stray write). Never `assert` on these - a release build would index the table out of bounds.
- Rule of thumb: if it can be caused by the outside world or the hardware, return a `status_t` and degrade to a safe state. If it can only be caused by a bug you can find in testing, assert.
- The safe-state hook must be simple, non-blocking and incapable of failing.

## Exercises (TODO)
1. Add a `DL_ALARM_LATCHED` state that needs two consecutive `EV_RESET` events within 3 ticks.
2. Count consecutive illegal events and force the safe state after 3 of them.
3. Make `fsm_post` ISR-safe on a real MCU: what must be `volatile` or atomic, and where would you disable interrupts?
4. Add a `const` per-transition guard callback (`bool (*guard)(ctx)`); compare `sizeof` of the table before and after.
5. Add an optional log hook so `printf` is not called from the engine.

## Interview questions
- Table-driven FSM vs `switch` vs state-pattern with function-per-state: trade-offs in size, speed, readability?
- Why return a status from every function, and how do you avoid ignoring it (`[[nodiscard]]`, `warn_unused_result`)?
- Where should the event queue drop data when full: newest or oldest? Why?
- What is a safe state for this device, and who decides it (hardware, spec, safety analysis)?
- Difference between a state timeout and a watchdog? Why must the watchdog be kicked from the main loop only?
- What happens to an event that was queued before the watchdog forced the safe state?
- Why is a `const` table placed in flash and what does that save in RAM?
- How do you test illegal transitions and fault paths without real hardware?
