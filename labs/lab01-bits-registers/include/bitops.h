#ifndef BITOPS_H
#define BITOPS_H

#include <stdbool.h>
#include <stdint.h>

#define BIT(n)            (1u << (n))
#define MASK(width)       ((1u << (width)) - 1u)
#define FIELD_PREP(shift, width, val) (((uint32_t)(val) & MASK(width)) << (shift))
#define FIELD_GET(shift, width, reg)  (((uint32_t)(reg) >> (shift)) & MASK(width))

/* Safe helpers: bit index is validated, avoids shifting by >= 32 (undefined behaviour). */
bool     bit_set(uint32_t *reg, unsigned bit);
bool     bit_clear(uint32_t *reg, unsigned bit);
bool     bit_toggle(uint32_t *reg, unsigned bit);
bool     bit_test(uint32_t reg, unsigned bit);
unsigned bit_count(uint32_t v);
bool     is_power_of_two(uint32_t v);
uint32_t reverse_bits(uint32_t v);
uint32_t swap_endian32(uint32_t v);
bool     is_little_endian(void);

#endif
