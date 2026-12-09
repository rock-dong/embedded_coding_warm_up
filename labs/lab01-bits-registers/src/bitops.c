#include "bitops.h"

bool bit_set(uint32_t *reg, unsigned bit)
{
    if (reg == NULL || bit >= 32u) {
        return false;
    }
    *reg |= BIT(bit);
    return true;
}

bool bit_clear(uint32_t *reg, unsigned bit)
{
    if (reg == NULL || bit >= 32u) {
        return false;
    }
    *reg &= ~BIT(bit);
    return true;
}

bool bit_toggle(uint32_t *reg, unsigned bit)
{
    if (reg == NULL || bit >= 32u) {
        return false;
    }
    *reg ^= BIT(bit);
    return true;
}

bool bit_test(uint32_t reg, unsigned bit)
{
    return bit < 32u && ((reg >> bit) & 1u) != 0u;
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
