#include <assert.h>

#include "bitops.h"

bool bit_set(uint32_t *reg, unsigned bit)
{
    /* Debug build: a NULL pointer or a bit index >= 32 is a caller bug, so stop right here instead
     * of letting it corrupt memory outside this function. Release (NDEBUG) removes the asserts and
     * the check below still rejects the call. */
    assert(reg != NULL);
    assert(bit < 32u);
    if (reg == NULL || bit >= 32u) {
        return false;
    }
    *reg |= BIT(bit);
    return true;
}

bool bit_clear(uint32_t *reg, unsigned bit)
{
    assert(reg != NULL);
    assert(bit < 32u);
    if (reg == NULL || bit >= 32u) {
        return false;
    }
    *reg &= ~BIT(bit);
    return true;
}

bool bit_toggle(uint32_t *reg, unsigned bit)
{
    assert(reg != NULL);
    assert(bit < 32u);
    if (reg == NULL || bit >= 32u) {
        return false;
    }
    *reg ^= BIT(bit);
    return true;
}

bool bit_test(uint32_t reg, unsigned bit)
{
    assert(bit < 32u);
    return bit < 32u && ((reg >> bit) & 1u) != 0u;
}

static bool field_valid(unsigned pos, unsigned width)
{
    return width >= 1u && width < 32u && pos + width <= 32u;
}

uint32_t field_set(uint32_t reg, unsigned pos, unsigned width, uint32_t val)
{
    assert(field_valid(pos, width));
    if (!field_valid(pos, width)) {
        return reg;
    }
    uint32_t mask = MASK(width) << pos;  /* the bits that belong to this field */
    reg &= ~mask;                        /* step 1: clear the old field value */
    reg |= (val << pos) & mask;          /* step 2: insert the new value, trimmed to the field */
    return reg;
}

bool bit_field_insert(uint32_t* reg, unsigned pos, unsigned width, uint32_t val)
{
    assert(reg != NULL);
    if (reg == NULL) {
        return false;
    }
    assert(field_valid(pos, width));
    if (!field_valid(pos, width)) {
        return false;
    }
    uint32_t mask = MASK(width) << pos;  /* the bits that belong to this field */
    *reg &= ~mask;                        /* step 1: clear the old field value */
    *reg |= (val << pos) & mask;          /* step 2: insert the new value, trimmed to the field */
    return true;
}

uint32_t field_get(uint32_t reg, unsigned pos, unsigned width)
{
    assert(field_valid(pos, width));
    if (!field_valid(pos, width)) {
        return 0u;
    }
    return (reg >> pos) & MASK(width);
}

/* Kernighan: each iteration clears the lowest set bit. */
unsigned bit_count(uint32_t v)
{
    unsigned n = 0;
    while (v != 0u) {
        v &= v - 1u;
        n++;
    }
    return n;
}

/* Returns true when v is a power of two (1, 2, 4, 8, 16, ...), i.e. exactly one bit is set.
 * Trick: v - 1 flips the lowest set bit and every bit below it, so v & (v - 1) is 0 only when v
 * has a single set bit. Example: 64 = 0b1000000, 63 = 0b0111111, 64 & 63 = 0 -> true.
 * 96 = 0b1100000, 95 = 0b1011111, 96 & 95 = 0b1000000 -> false. v == 0 is excluded: 0 & (0 - 1)
 * is also 0, but 0 is not a power of two. Used e.g. for ring-buffer sizes, where "index & (size -
 * 1)" replaces a slow modulo. */
bool is_power_of_two(uint32_t v)
{
    return v != 0u && (v & (v - 1u)) == 0u;
}

uint32_t reverse_bits(uint32_t v)
{
    uint32_t r = 0;
    for (unsigned i = 0; i < 32u; i++) {
        r = (r << 1) | (v & 1u);
        v >>= 1;
    }
    return r;
}

uint32_t swap_endian32(uint32_t v)
{
    return ((v & 0x000000FFu) << 24) |
           ((v & 0x0000FF00u) << 8)  |
           ((v & 0x00FF0000u) >> 8)  |
           ((v & 0xFF000000u) >> 24);
}

bool is_little_endian(void)
{
    const uint16_t probe = 0x0001u;
    return *(const uint8_t *)&probe == 1u;
}

uint16_t load_be16(const uint8_t *p)
{
    assert(p != NULL);
    return (uint16_t)(((unsigned)p[0] << 8) | p[1]);
}

uint32_t load_le32(const uint8_t *p)
{
    assert(p != NULL);
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
