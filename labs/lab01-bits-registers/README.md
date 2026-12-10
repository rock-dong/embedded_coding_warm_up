# Lab 01 - Bits, masks and registers

**Theme:** stability (undefined behaviour), memory-mapped I/O, signed/unsigned traps.

## Goals
- Set, clear, toggle and test bits safely.
- Read-modify-write a multi-bit register field: read the register into a local copy, prepare the value with `field_set` (clear, then insert), and write the register once. `field_get` reads a field back.
- Know why registers are `volatile` and why `BIT(n)` uses `1u`.
- Spot integer-promotion and signed/unsigned traps.
- Detect endianness and swap byte order.
- Build a value from bytes with an explicit byte order (`load_be16`, `load_le32`) instead of casting a buffer.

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

## How `pos`, `width` and `val` work
- `pos`: bit index where the field starts (bit 0 is the least significant bit).
- `width`: number of bits in the field, so the field covers bits `pos` to `pos + width - 1`.
- `val`: the number to store; it must fit in `width` bits (0 to `MASK(width)`).

Example: `field_set(reg, 4, 3, 5)` writes MODE = 5 into bits 4..6 (only the low byte of the register is shown):

```
bit index   7   6   5   4   3   2   1   0
                ^---^---^
                MODE field: pos = 4, width = 3

old reg     0   1   1   1   0   1   1   1   = 0x77  (MODE = 111 = 7)
mask        0   1   1   1   0   0   0   0   = MASK(3) << 4 = 0x70
~mask       1   0   0   0   1   1   1   1
step 1      0   0   0   0   0   1   1   1   = reg & ~mask  (field cleared)
val << pos  0   1   0   1   0   0   0   0   = 5 << 4
step 2      0   1   0   1   0   1   1   1   = step 1 | (val << pos) = 0x57  (MODE = 101 = 5)
```

## Endianness cheat sheet
- Little endian (low byte at the lowest address): x86, **STM32 / ARM Cortex-M** (in practice), RISC-V (in practice).
- Big endian: network byte order (TCP/IP), PowerPC (automotive and telecom), 68k/ColdFire, SPARC, IBM Z, 8051 (Keil); MIPS, SuperH and ARM can be configured either way.
- The byte order belongs to the CPU, not the RTOS (VxWorks, QNX, INTEGRITY just inherit it from the chip).
- Data from outside has its own order: many I2C sensors and all network headers are big endian even on a little-endian STM32. Convert with shifts (`load_be16`), not with a pointer cast.

## Reading `const` on pointers
Read the declaration from right to left. `const` applies to what is on its left (or to what is on its right if nothing is on its left).

| Declaration | Meaning | `*p = x` | `p++` |
|---|---|---|---|
| `const uint8_t *p` | pointer to a `const uint8_t` (content is read-only) | not allowed | allowed |
| `uint8_t const *p` | same as above | not allowed | allowed |
| `uint8_t *const p` | `const` pointer to `uint8_t` (pointer is fixed) | allowed | not allowed |
| `const uint8_t *const p` | both are fixed | not allowed | not allowed |

`load_be16(const uint8_t *p)` promises only to read the bytes, so the caller may pass a `const` buffer or a read-only array.

## How a rotate works
Safe rotate left of a 32-bit `x` by `n`: `(x << n) | (x >> ((32u - n) & 31u))`. The `& 31` keeps the right-shift count in 0..31, so `n = 0` never shifts by 32 (undefined behaviour). The Linux kernel writes the same thing as `(x << (n & 31)) | (x >> ((-n) & 31))` in `rol32`.

Example: `x = 0xA55AE77E`, `n = 8`, so the right-shift count is `(32 - 8) & 31 = 24`:

```
x           1010 0101 0101 1010 1110 0111 0111 1110   = 0xA55AE77E
            <-top 8-> <-- low 24 bits -->

x << 8      0101 1010 1110 0111 0111 1110 0000 0000   = 0x5AE77E00
            the low 24 bits moved up, the top 8 bits fell off, zeros fill the bottom

x >> 24     0000 0000 0000 0000 0000 0000 1010 0101   = 0x000000A5
            the top 8 bits moved down to the bottom, the low 24 bits fell off, zeros fill the top

OR (|)      0101 1010 1110 0111 0111 1110 1010 0101   = 0x5AE77EA5
```

The right-shift count 24 is the complement of the rotate count (32 - n = 32 - 8). Where it comes from in the kernel form, `(-n) & 31` with `n = 8` (`n` is `unsigned`, so `-n` wraps around modulo 2^32):

```
n           0000 0000 0000 0000 0000 0000 0000 1000   = 8
~n          1111 1111 1111 1111 1111 1111 1111 0111   flip every bit
-n = ~n + 1 1111 1111 1111 1111 1111 1111 1111 1000   = 0xFFFFFFF8 (2^32 - 8)
31          0000 0000 0000 0000 0000 0000 0001 1111   mask: keep the low 5 bits
-n & 31     0000 0000 0000 0000 0000 0000 0001 1000   = 24  (same as (32 - 8) & 31)
```

Only the low 5 bits (`11000` = 24) survive the mask. That is the right-shift count: `x >> 24` leaves just the top 8 bits.

Each shift keeps the bits the other one drops, and the zero fill of one lies where the other has data, so `|` joins them without overlap. In bytes, `A5 5A E7 7E` became `5A E7 7E A5`: the top byte wrapped around to the bottom. For `n = 0` the right shift is also by 0, giving `x | x = x`.

## Exercises (TODO)
1. Add `bool bit_field_insert(uint32_t *reg, unsigned pos, unsigned width, uint32_t val)`: the in-place, checked sibling of `field_set`. Unlike `field_set` (which silently trims `val`), it must return `false` and leave `*reg` unchanged when the field is invalid or `val` does not fit in `width` bits.
2. Add `rotate_left32` and make sure a rotate by 0 or 32 is not undefined behaviour.
3. Add a `STATUS` poll loop with a timeout counter (no infinite wait).
4. Print `sizeof(uart_regs_t)` and the offset of each field with `offsetof`.
5. Add `store_be32(uint8_t *p, uint32_t v)` and check that `load_be16` of its first two bytes returns the high half.

## Interview questions
- Why is `1 << 31` undefined for `int`, and what is the fix?
- What does `volatile` guarantee, and what does it NOT guarantee (atomicity, ordering)?
- How do you clear a field and set a new value in one read-modify-write?
- Why does `(uint8_t)~x` differ from `~x` when comparing?
- How do you test endianness at run time? Which is more common on ARM Cortex-M?
- Count set bits without a loop over all 32 bits.
- How do you check for a power of two in O(1)?
