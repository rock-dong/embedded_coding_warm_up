#ifndef BITOPS_H
#define BITOPS_H

#include <stdbool.h>
#include <stdint.h>

#define BIT(n)            (1u << (n))
#define MASK(width)       ((1u << (width)) - 1u)

/* Multi-bit register fields. 'pos' is the lowest bit of the field, 'width' its number of bits.
 * field_set returns 'reg' with the field replaced by 'val'; field_get reads the field back.
 * They work on a value, not on the hardware register: read the register into a local variable,
 * prepare the value with field_set, then write the register once.
 * An invalid pos/width leaves the value unchanged (set) or returns 0 (get). */
uint32_t field_set(uint32_t reg, unsigned pos, unsigned width, uint32_t val);
uint32_t field_get(uint32_t reg, unsigned pos, unsigned width);

/* Safe helpers: bit index is validated, avoids shifting by >= 32 (undefined behaviour).
 * Every checked helper (bit_set/clear/toggle/test, field_set/get) also asserts on a NULL pointer,
 * a bad bit index or a bad field position/width in Debug builds; Release (NDEBUG) keeps only the
 * checks and returns false / the unchanged value / 0. */
bool     bit_set(uint32_t *reg, unsigned bit);
bool     bit_clear(uint32_t *reg, unsigned bit);
bool     bit_toggle(uint32_t *reg, unsigned bit);
bool     bit_test(uint32_t reg, unsigned bit);
unsigned bit_count(uint32_t v);
bool     is_power_of_two(uint32_t v);  /* true for 1, 2, 4, 8, ...; false for 0 and everything else */
uint32_t reverse_bits(uint32_t v);
uint32_t swap_endian32(uint32_t v);
bool     is_little_endian(void);

/* Build a value from bytes in a stated byte order (be = most significant byte first, le = least
 * significant byte first). They shift and OR the bytes, so they give the same result on any CPU
 * and need no alignment, unlike casting a buffer to uint16_t* / uint32_t*. */
uint16_t load_be16(const uint8_t *p);
uint32_t load_le32(const uint8_t *p);

#endif
