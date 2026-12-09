#include "memdump.h"

#include <stdio.h>
#include <string.h>

void mem_dump(const void *p, size_t len, size_t mark)
{
    const uint8_t *b = (const uint8_t *)p;
    if (b == NULL) {
        return;
    }
    for (size_t i = 0; i < len; i++) {
        if (i % 8u == 0u) {
            printf("  %p:", (const void *)(b + i));
        }
        printf(" %02X%c", b[i], (i == mark) ? '<' : ' ');
        if (i % 8u == 7u || i + 1u == len) {
            printf("\n");
        }
    }
}

void mem_dump_around(const uint8_t *base, size_t total, size_t obj_off, size_t obj_size)
{
    if (base == NULL || obj_off + obj_size > total) {
        return; /* never dump outside the array we own */
    }
    mem_dump(base, total, obj_off);
}

int is_aligned(const void *p, size_t align)
{
    return ((uintptr_t)p & (align - 1u)) == 0u;
}

uint32_t load_u32_unaligned(const uint8_t *p)
{
    uint32_t v;
    memcpy(&v, p, sizeof v);
    return v;
}

uint32_t load_u32_le(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
