# Lab 01 - Bits, masks and registers

**Theme:** stability (undefined behaviour), memory-mapped I/O, signed/unsigned traps.

## Goals
- Set, clear, toggle and test bits safely.
- Read-modify-write a multi-bit register field with `FIELD_PREP` / `FIELD_GET`.
- Know why registers are `volatile` and why `BIT(n)` uses `1u`.
- Spot integer-promotion and signed/unsigned traps.
- Detect endianness and swap byte order.

## Files
- `include/bitops.h`, `src/bitops.c`: safe helpers (range-checked, `NULL`-checked).
- `src/main.c`: simulated UART register block and demos.

## Build, run, debug
Run from the repository root `D:\EmbeddedCCPlusPractise` (where `CMakePresets.json` lives), not from this lab folder.
```powershell
cd D:\EmbeddedCCPlusPractise
cmake --preset debug
cmake --build --preset debug --target lab01_bits_registers
.\build\debug\labs\lab01-bits-registers\lab01_bits_registers.exe
```
In VS Code: select the `lab01_bits_registers` launch target in CMake Tools, then run **Debug CMake lab target (gdb)** (F5).
Try watching `g_uart.CTRL`, `&g_uart`, and `*(unsigned char*)&g_uart` in the Watch panel.

## Exercises (TODO)
1. Add `bit_field_insert(uint32_t *reg, unsigned pos, unsigned width, uint32_t val)` with range checks.
2. Add `rotate_left32` and make sure a rotate by 0 or 32 is not undefined behaviour.
3. Add a `STATUS` poll loop with a timeout counter (no infinite wait).
4. Print `sizeof(uart_regs_t)` and the offset of each field with `offsetof`.

## Interview questions
- Why is `1 << 31` undefined for `int`, and what is the fix?
- What does `volatile` guarantee, and what does it NOT guarantee (atomicity, ordering)?
- How do you clear a field and set a new value in one read-modify-write?
- Why does `(uint8_t)~x` differ from `~x` when comparing?
- How do you test endianness at run time? Which is more common on ARM Cortex-M?
- Count set bits without a loop over all 32 bits.
- How do you check for a power of two in O(1)?
