# Lab 08 - Embedded-style C++: RAII, rule of 0/3/5, no-heap hot paths

**Theme:** stability (resource leaks, exception safety, double close), memory (no heap, static storage, constexpr in flash), performance (zero-cost abstractions, move vs copy).

## Goals
- Wrap hardware and OS resources in RAII types (`GpioPin`, `ScopedLock`) so every exit path releases them.
- Use `std::unique_ptr` with a custom deleter for a C-style handle (`fake_open` / `fake_close`).
- Tell rule of 3, rule of 5 and rule of 0 apart, and see copy/move counters prove it.
- Move tables and checks to compile time with `constexpr` and `static_assert`.
- Build a fixed-capacity container (`StaticVector`) with no heap, and use placement new with an explicit destructor call.
- Prove a hot path performs zero heap allocations by overriding global `operator new` / `delete`.

## Files
- `include/raii.hpp`: `GpioPin`, `ScopedLock`, `SimIrqMask`, fake file API, `UniqueFile`.
- `include/buffers.hpp`: `LegacyBuffer` (rule of 3), `MoveBuffer` (rule of 5, move-only), `Frame` / `Packet` (rule of 0), counters.
- `include/crc.hpp`: constexpr CRC-32 table and function, `static_assert` against the standard check value.
- `include/static_vector.hpp`: `StaticVector<T, N>` (`std::array` based) and `InPlace<T>` (placement new into aligned storage).
- `include/alloc_counter.hpp`, `src/alloc_counter.cpp`: global `operator new/delete` replacement and `AllocProbe`.
- `src/main.cpp`: six demos with `[PASS]` / `[FAIL]` checks; exit code is non-zero on any failure.

## Build, run, debug
Run from the repository root `D:\EmbeddedCCPlusPractise` (where `CMakePresets.json` lives), not from this lab folder.
```powershell
cd D:\EmbeddedCCPlusPractise
cmake --preset debug
cmake --build --preset debug --target lab08_cpp_raii_embedded
.\build\debug\labs\lab08-cpp-raii-embedded\lab08_cpp_raii_embedded.exe
```
In VS Code: select the `lab08_cpp_raii_embedded` launch target in CMake Tools, then run **Debug CMake lab target (gdb)** (F5).
Set breakpoints in `~GpioPin`, `MoveBuffer(MoveBuffer&&)` and `operator new` to see when each runs.

### `-fno-exceptions -fno-rtti`
Bare-metal C++ usually disables exceptions (unwinding tables cost flash and timing is unpredictable) and RTTI (type info costs flash).
This lab never uses `throw`, `try`, `dynamic_cast` or `typeid`, so it also builds with the profile:
```powershell
cmake --preset debug -DEMBEDDED_NO_EXCEPTIONS=ON
cmake --build --preset debug --target lab08_cpp_raii_embedded
```
The option (default `OFF`) only affects this lab target. Notes:
- Failures become return values (`bool`, `nullptr`) instead of exceptions; allocation failure here calls `std::abort()`.
- A failing constructor cannot signal errors without exceptions, so use two-phase init or a `valid()` flag (see `GpioPin`).
- Standard library parts that throw (`std::vector::at`, `std::function` empty call, `new` failure) become `abort`/UB-like; know which you use.
- Also consider `-ffunction-sections -fdata-sections -Wl,--gc-sections` and `-fno-threadsafe-statics` on real targets.

## Exercises (TODO)
1. Add a `GpioPin::toggle()` and make `GpioPin` refuse to be constructed on a pin already configured as an input.
2. Make `StaticVector` work for non-default-constructible `T` by using aligned raw storage and placement new (destroy elements in `clear()` and the destructor).
3. Add `emplace_back` to `StaticVector` and a `static_assert` that the capacity fits a given RAM budget.
4. Remove `noexcept` from `MoveBuffer`'s move constructor and observe what `std::vector` growth does with `LegacyBuffer` vs `MoveBuffer`.
5. Add a constexpr CRC-8 or sine lookup table and verify a few entries with `static_assert`.
6. Add a `ScopedLock` that supports early `unlock()` and an `adopt` tag, like `std::unique_lock`.

## Interview questions
- What is RAII, and why is it better than `goto cleanup` or manual `close()` calls in embedded code?
- Rule of 3 vs rule of 5 vs rule of 0: when does the compiler stop generating moves?
- Why should move constructors be `noexcept`? What does `std::vector` do if they are not?
- What does `std::move` actually do? Is the moved-from object safe to use?
- How does a custom deleter change `sizeof(std::unique_ptr)`? (stateless vs function pointer vs lambda with captures)
- Why avoid the heap in embedded systems (fragmentation, non-deterministic time, failure handling)? What are the alternatives (static pools, `std::array`, `pmr` with a fixed arena)?
- What is placement new, why do you call the destructor explicitly, and why `alignas`?
- What do `constexpr`, `consteval` and `static_assert` buy you versus macros and run-time init?
- What do `-fno-exceptions` and `-fno-rtti` remove? What breaks when you use them?
- How would you detect an unexpected allocation in a real-time loop (override `operator new`, linker `--wrap=malloc`, assert in a hook)?
