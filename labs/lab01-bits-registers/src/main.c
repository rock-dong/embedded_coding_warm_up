/*
 * Lab 01 - Bits, masks and registers.
 *
 * Purpose: practise the bit-level skills every firmware engineer needs and interviewers probe:
 * set/clear/toggle/test bits, read-modify-write of multi-bit register fields, why registers are
 * 'volatile', and why shifts need unsigned operands (1 << 31 on int is undefined behaviour).
 * Getting these wrong causes silent register corruption and undefined behaviour (stability).
 *
 * Demos in this file (all run against a simulated UART register block in ordinary RAM):
 *   1. demo_register_fields  - FIELD_PREP / FIELD_GET on CTRL (MODE and DIV fields).
 *   2. demo_signed_unsigned  - sign extension, integer promotion of ~u, BIT(31) with 1u.
 *   3. demo_helpers          - range-checked bit helpers, popcount, endianness, byte swap.
 *
 * Run / debug (target lab01_bits_registers), from the repo root D:\EmbeddedCCPlusPractise:
 *   cmake --build --preset debug --target lab01_bits_registers
 *   .\build\debug\labs\lab01-bits-registers\lab01_bits_registers.exe
 *
 * Expected output (exit code 0): CTRL = 0x00006817, MODE = 5, DIV = 104; 0x8E as int8_t = -114;
 * (uint8_t)~u = 0x71; BIT(31) = 0x80000000; r = 0x80000001; popcount(0xF0F0) = 8; byte swap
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
 * Builds a CTRL value with read-modify-write: clear the MODE field, then OR in MODE=5, DIV=104,
 * EN and IRQ_EN. Interview point: always clear a field before inserting a new value.
 * Expected CTRL = 0x6817 (DIV 104 << 8 | MODE 5 << 2 | IRQ_EN | EN). Step through in the debugger.
 */
static void demo_register_fields(void)
{
    printf("== register fields ==\n");
    uart_regs_t *uart = &g_uart;

    uart->CTRL = 0;
    /* Read-modify-write: clear the field first, then OR in the new value. */
    uint32_t ctrl = uart->CTRL;
    ctrl &= ~(MASK(CTRL_MODE_W) << CTRL_MODE_POS);
    ctrl |= FIELD_PREP(CTRL_MODE_POS, CTRL_MODE_W, 5u);
    ctrl |= FIELD_PREP(CTRL_DIV_POS, CTRL_DIV_W, 104u);
    ctrl |= CTRL_EN | CTRL_IRQ_EN;
    uart->CTRL = ctrl;

    printf("CTRL    = 0x%08" PRIX32 "\n", uart->CTRL);
    printf("MODE    = %" PRIu32 "\n", FIELD_GET(CTRL_MODE_POS, CTRL_MODE_W, uart->CTRL));
    printf("DIV     = %" PRIu32 "\n", FIELD_GET(CTRL_DIV_POS, CTRL_DIV_W, uart->CTRL));
}

/*
 * Shows the classic signed/unsigned traps: 0x8E reinterpreted as int8_t is -114, ~u is evaluated
 * as int after integer promotion (0xFFFFFF71) so it differs from (uint8_t)~u (0x71), and BIT(31)
 * is only well defined because the macro shifts an unsigned 1u.
 */
static void demo_signed_unsigned(void)
{
    printf("== signed / unsigned traps ==\n");
    uint8_t u = 0x8E;
    int8_t  s = (int8_t)u;
    printf("uint8_t 0x8E = %u, as int8_t = %d\n", (unsigned)u, (int)s);

    /* Integer promotion: ~u is computed as int, so comparing to u is not what it looks like. */
    uint8_t inv = (uint8_t)~u;
    printf("~u (promoted int) = 0x%X, (uint8_t)~u = 0x%X\n", (unsigned)~u, (unsigned)inv);

    /* Shifting a signed 1 into the sign bit is undefined; BIT() uses 1u for that reason. */
    printf("BIT(31) = 0x%08X\n", BIT(31));
}

/*
 * Exercises the safe helpers from bitops.h: set/clear/toggle/test on a plain variable (ends as
 * 0x80000001), a rejected out-of-range bit_set(&r, 40) returning 0, popcount, power-of-two test,
 * bit reversal, 32-bit byte swap and run-time endianness detection.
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
    printf("bit_set out of range returns %d\n", bit_set(&r, 40));
    printf("popcount(0xF0F0) = %u\n", bit_count(0xF0F0u));
    printf("is_power_of_two(64)=%d, (96)=%d\n", is_power_of_two(64), is_power_of_two(96));
    printf("reverse_bits(0x1)  = 0x%08" PRIX32 "\n", reverse_bits(1u));
    printf("swap_endian32(0x11223344) = 0x%08" PRIX32 "\n", swap_endian32(0x11223344u));
    printf("host is %s-endian\n", is_little_endian() ? "little" : "big");
}

/* Runs the three demos in order; returns 0 (nothing is asserted, output is checked by eye). */
int main(void)
{
    demo_register_fields();
    demo_signed_unsigned();
    demo_helpers();
    return 0;
}
