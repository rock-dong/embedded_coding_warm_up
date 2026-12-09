#ifndef MEMDUMP_H
#define MEMDUMP_H

#include <stddef.h>
#include <stdint.h>

/* Hex-dump `len` bytes starting at `p`; `mark` is the offset to flag with '<' (or SIZE_MAX for none). */
void mem_dump(const void *p, size_t len, size_t mark);

/* Dump `before` bytes ahead of and `after` bytes behind an object of `size` bytes.
 * Reading neighbours is only safe here because the caller owns the surrounding array. */
void mem_dump_around(const uint8_t *base, size_t total, size_t obj_off, size_t obj_size);

/* True if `p` is aligned to `align` (power of two). */
int is_aligned(const void *p, size_t align);

/* Portable unaligned load: no UB, compiles to one load where the CPU allows it. */
uint32_t load_u32_unaligned(const uint8_t *p);

/* Byte-wise little-endian load: also independent of host endianness. */
uint32_t load_u32_le(const uint8_t *p);

#endif
