/*
 * Lab 01 - Bits, masks and registers.
 *
 * Purpose: practise the bit-level skills every firmware engineer needs and interviewers probe:
 * set/clear/toggle/test bits, read-modify-write of multi-bit register fields, why registers are
 * 'volatile', and why shifts need unsigned operands (1 << 31 on int is undefined behaviour).
 * Getting these wrong causes silent register corruption and undefined behaviour (stability).
 *
 * Demos in this file (all run against a simulated UART register block in ordinary RAM):
 *   1. demo_register_fields  - field_set / field_get on CTRL (MODE and DIV fields).
 *   2. demo_signed_unsigned  - integer promotion (zero- vs sign-extension), BIT(31) with 1u.
 *   3. demo_endianness       - byte order in memory, load_be16 / load_le32 from a byte buffer.
 *   4. demo_helpers          - range-checked bit helpers, popcount, endianness check, byte swap.
 *
 * Run / debug (target lab01_bits_registers), from the repo root D:\EmbeddedCCPlusPractise:
 *   cmake --build --preset debug --target lab01_bits_registers
 *   .\build\debug\labs\lab01-bits-registers\lab01_bits_registers.exe
 *
 * Expected output (exit code 0): CTRL = 0x00006897, MODE = 5, DIV = 104; 0x8E as int8_t = -114;
 * int8_t -114 as uint8_t = 142 (0x8E);
 * promoted uint8_t = 142 (0x0000008E) vs promoted int8_t = -114 (0xFFFFFF8E); u == 0x8E is 1 but
 * s == 0x8E is 0; BIT(31) = 0x80000000; memory order 78 56 34 12, load_be16 = 0x1234, load_le32 =
 * 0x78563412; r = 0x80000001; popcount(0xF0F0) = 8; byte swap
 * 0x44332211; "host is little-endian" on x86/ARM Cortex-M.
 * Debugger: watch g_uart.CTRL, &g_uart and *(unsigned char *)&g_uart (byte view shows endianness).
 */
#include <inttypes.h>
#include <stdio.h>

#include "bitops.h"

/* Simulated memory-mapped peripheral. 'volatile' stops the compiler from caching
 * or removing accesses; on real hardware this struct would sit at a fixed address. */
typedef struct {
    volatile uint32_t CTRL;   /* [0] EN  [1] IRQ_EN  [4:2] MODE  [15:8] DIV */
    volatile uint32_t STATUS; /* [0] BUSY [1] DONE */
    volatile uint32_t DATA;
} uart_regs_t;

#define CTRL_EN       BIT(0)
#define CTRL_IRQ_EN   BIT(1)
#define CTRL_MODE_POS 2u
#define CTRL_MODE_W   3u
#define CTRL_DIV_POS  8u
#define CTRL_DIV_W    8u

static uart_regs_t g_uart; /* stands in for (uart_regs_t *)0x40011000 */

/*
 * Builds a CTRL value with read-modify-write: read the register into a local copy, prepare the new
 * value on that copy with field_set (MODE=5, DIV=104, clearing the old field bits first), OR in EN
 * and IRQ_EN, then write the register once. field_set only returns a value; it is never applied to
 * the register directly. Press F11 on a field_set call to step through its two steps.
 * Expected CTRL = 0x6897 (DIV 104 << 8 | kept bit 7 | MODE 5 << 2 | IRQ_EN | EN); the old MODE=7
 * is replaced and bit 7 survives. Step through in the debugger.
 */
static void demo_register_fields(void)
{
    printf("== register fields ==\n");
    uart_regs_t *uart = &g_uart;

    /* Pretend reset value: MODE holds an old value (7) and bit 7 is a bit this code does not
     * own. The steps below must replace MODE and DIV but keep bit 7. */
    uart->CTRL = 0x9Cu;
    /* 1. Read the register once into a local copy. */
    uint32_t ctrl = uart->CTRL;
    /* 2. Prepare the new value on the copy: field_set only builds a value, it never touches the
     *    hardware register. Do not write the register between these steps, because the hardware
     *    would see half-updated, invalid settings. */
    ctrl = field_set(ctrl, CTRL_MODE_POS, CTRL_MODE_W, 5u);
    ctrl = field_set(ctrl, CTRL_DIV_POS, CTRL_DIV_W, 104u);
    ctrl |= CTRL_EN | CTRL_IRQ_EN;
    /* 3. Write the finished value back with a single store to the register. */
    uart->CTRL = ctrl;

    printf("CTRL    = 0x%08" PRIX32 "\n", uart->CTRL);
    printf("MODE    = %" PRIu32 "\n", field_get(uart->CTRL, CTRL_MODE_POS, CTRL_MODE_W));
    printf("DIV     = %" PRIu32 "\n", field_get(uart->CTRL, CTRL_DIV_POS, CTRL_DIV_W));
}

/*
 * Shows the classic signed/unsigned traps: 0x8E as uint8_t is 142 but as int8_t is -114, integer
 * promotion widens uint8_t with 0 bits (0x0000008E) but int8_t with its sign bit (0xFFFFFF8E),
 * so the same byte compares differently, and BIT(31) is only well defined because the macro
 * shifts an unsigned 1u.
 */
static void demo_signed_unsigned(void)
{
    printf("== signed / unsigned traps ==\n");
    uint8_t u = 0x8E;
    int8_t  s = (int8_t)u;
    printf("uint8_t 0x8E = %u, as int8_t = %d\n", (unsigned)u, (int)s);

    /* int8_t to uint8_t is well defined: the value wraps modulo 256, so -114 becomes 142 and the
     * bit pattern stays 0x8E. (The opposite direction, 142 to int8_t, is implementation-defined.) */
    int8_t  neg = -114;
    uint8_t neg_u = (uint8_t)neg;
    printf("int8_t -114 = %d, as uint8_t = %u (0x%02X)\n", (int)neg, (unsigned)neg_u, (unsigned)neg_u);
    /* Integer promotion: a type smaller than int is converted to int before it is used in an
     * expression. uint8_t is padded with 0 bits; int8_t is sign-extended, i.e. padded with copies
     * of its sign bit, so a negative value stays negative. The conversion is implicit. */
    int pu = u;
    int ps = s;
    printf("promoted uint8_t 0x8E = %d (0x%08X)\n", pu, (unsigned)pu);
    printf("promoted int8_t  0x8E = %d (0x%08X)\n", ps, (unsigned)ps);

    /* Promotion keeps the value (u stays 142, s stays -114) but changes the bits of s: they are
     * widened from 0x8E to 0xFFFFFF8E. So s never equals 142; masking with 0xFF drops the extra
     * sign bits and gives the original byte 0x8E back. */
    int target = 0x8E;
    printf("u == 0x8E is %d, s == 0x8E is %d, (s & 0xFF) == 0x8E is %d\n",
           u == target, s == target, (s & 0xFF) == target);

    /* Shifting a signed 1 into the sign bit is undefined; BIT() uses 1u for that reason. */
    printf("BIT(31) = 0x%08X\n", BIT(31));
}

/*
 * Shows byte order. A uint32_t 0x12345678 is stored byte by byte: the byte view prints 78 56 34 12
 * on a little-endian CPU (STM32 / ARM Cortex-M, x86, RISC-V) and 12 34 56 78 on a big-endian one
 * (some PowerPC, MIPS, 68k). Data that arrives from outside has its own byte order: the same two
 * bytes 12 34 read as big endian (many I2C sensors, network headers) give 0x1234 and as little
 * endian give 0x3412. load_be16 / load_le32 state the order explicitly, so the result does not
 * depend on the CPU. Watch 'word' and 'bytes' in the debugger Memory view to see it.
 */
static void demo_endianness(void)
{
    printf("== endianness ==\n");
    const uint32_t word = 0x12345678u;
    const uint8_t *bytes = (const uint8_t *)&word;   /* byte view of the same 4 bytes */
    printf("memory order of 0x12345678: %02X %02X %02X %02X (%s-endian)\n",
           bytes[0], bytes[1], bytes[2], bytes[3], is_little_endian() ? "little" : "big");

    const uint8_t wire[4] = {0x12u, 0x34u, 0x56u, 0x78u};   /* pretend bytes from a sensor / packet */
    printf("load_be16(12 34)    = 0x%04X\n", load_be16(wire));
    printf("load_le32(12 34 56 78) = 0x%08" PRIX32 "\n", load_le32(wire));
}

/*
 * Exercises the safe helpers from bitops.h: set/clear/toggle/test on a plain variable (ends as
 * 0x80000001), popcount, power-of-two test, bit reversal, 32-bit byte swap and run-time
 * endianness detection. The last step calls bit_set(&r, 40) on purpose: in a Debug build the
 * assert in bit_set fires and aborts the program (the debugger stops there); in a Release build
 * (NDEBUG) the asserts are removed and the call returns 0.
 */
static void demo_helpers(void)
{
    printf("== helpers ==\n");
    uint32_t r = 0;
    bit_set(&r, 3);
    bit_set(&r, 31);
    bit_toggle(&r, 0);
    bit_clear(&r, 3);
    printf("r = 0x%08" PRIX32 ", bit31=%d, bit3=%d\n", r, bit_test(r, 31), bit_test(r, 3));
    printf("popcount(0xF0F0) = %u\n", bit_count(0xF0F0u));
    printf("is_power_of_two(64)=%d, (96)=%d\n", is_power_of_two(64), is_power_of_two(96));
    printf("reverse_bits(0x1)  = 0x%08" PRIX32 "\n", reverse_bits(1u));
    printf("swap_endian32(0x11223344) = 0x%08" PRIX32 "\n", swap_endian32(0x11223344u));
    printf("host is %s-endian\n", is_little_endian() ? "little" : "big");

    /* Deliberate bad call: bit index 40 is out of range. Debug -> assert fires. */
    fflush(stdout);
    printf("bit_set out of range returns %d\n", bit_set(&r, 40));
}

/* Runs the four demos in order; returns 0 (nothing is asserted, output is checked by eye). */
int main(void)
{
    demo_register_fields();
    demo_signed_unsigned();
    demo_endianness();
    demo_helpers();
    return 0;
}
