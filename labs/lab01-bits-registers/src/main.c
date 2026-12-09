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

int main(void)
{
    demo_register_fields();
    demo_signed_unsigned();
    demo_helpers();
    return 0;
}
