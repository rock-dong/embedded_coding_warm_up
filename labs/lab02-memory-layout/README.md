# Lab 02 - Memory layout

**Theme:** memory (alignment, padding, sections), stability (dangling pointers, misaligned access), RAM budget.

## Goals
- Predict `sizeof`, `alignof` and `offsetof` of a struct, and shrink it by reordering members.
- Know where stack, heap, `.data`, `.bss` and `.rodata` objects live and what each costs (flash vs RAM).
- Use pointer arithmetic and understand array-to-pointer decay.
- Recognise use-after-scope / dangling pointers and apply a safe alternative.
- Inspect raw bytes (and neighbours) of an object, like the debugger memory view.
- Explain the cost of misaligned access and avoid `packed` structs via explicit (de)serialisation.

## Files
- `include/memdump.h`, `src/memdump.c`: hex dump, alignment check, portable unaligned loads (`memcpy`, byte-wise).
- `src/main.c`: six demos (layout, regions, pointers, scope lifetime, raw bytes, misalignment).

## Build, run, debug
Run from the repository root `D:\EmbeddedCCPlusPractise` (where `CMakePresets.json` lives), not from this lab folder.
```powershell
cd D:\EmbeddedCCPlusPractise
cmake --preset debug
cmake --build --preset debug --target lab02_memory_layout
.\build\debug\labs\lab02-memory-layout\lab02_memory_layout.exe
```
In VS Code: select the `lab02_memory_layout` launch target in CMake Tools, then run **Debug CMake lab target (gdb)** (F5).
Try watching `arena`, `&word`, `sizeof(sensor_bad_t)` and open the Memory view at `&arena[6]`.

## Exercises (TODO)
1. Add a third struct with a `bool` and a `double`; predict size and offsets before running.
2. Add `size_t padding_bytes(...)` using `offsetof` differences and print the waste percentage.
3. Write `store_u32_le` and a round-trip test for the wire format.
4. Time `load_u32_unaligned` vs aligned loads over a 1 MiB buffer in a loop (use `volatile` sink).
5. Print the addresses again with `-O2`; which locals disappeared into registers?
6. Add a linker-style check: assert `g_big_bss` is zero at start of `main`.

## Interview questions
- Why does `sizeof` of a struct often exceed the sum of its members? How do you reduce it?
- What is the difference between `.data`, `.bss` and `.rodata`, and which consume flash?
- What happens to a `static const` table on a Harvard/Cortex-M target? How does `const` affect placement?
- Why is `*(uint32_t *)&buf[1]` undefined even on a CPU that tolerates unaligned loads?
- What are the downsides of `__attribute__((packed))`?
- What does `sizeof` return for an array parameter, and why?
- Why is a pointer one past the end of an array valid, but its dereference is not?
- Why is returning the address of a local variable a bug? Name three safe alternatives.
- Which grows towards which: stack and heap? What detects a collision on a bare-metal MCU?
