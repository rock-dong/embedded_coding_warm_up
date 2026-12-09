#ifndef POOL_H
#define POOL_H

#include <stddef.h>
#include <stdint.h>

/* Slot layout:  | front guard (POOL_GUARD) | payload (block_size) | rear guard (>= POOL_REAR_MIN) |
 * The front guard holds a 4-byte state tag followed by canary bytes, so one slot stride is a
 * multiple of POOL_ALIGN and every payload is POOL_ALIGN-aligned. */
#define POOL_ALIGN    16u
#define POOL_GUARD    16u
#define POOL_REAR_MIN 8u

#define POOL_ALIGN_UP(x, a)   ((((x) + (a) - 1u) / (a)) * (a))
#define POOL_STRIDE(bsize)    POOL_ALIGN_UP(POOL_GUARD + (bsize) + POOL_REAR_MIN, POOL_ALIGN)
#define POOL_STORAGE(bsize, n) (POOL_STRIDE(bsize) * (n))

typedef enum {
    POOL_OK = 0,
    POOL_ERR_CONFIG,
    POOL_ERR_NULL,
    POOL_ERR_INVALID_PTR,
    POOL_ERR_DOUBLE_FREE,
    POOL_ERR_CORRUPT_FRONT, /* buffer underrun or stray write before the block */
    POOL_ERR_CORRUPT_REAR   /* buffer overflow past the end of the block */
} pool_status_t;

typedef struct {
    size_t in_use;
    size_t high_water;
    size_t alloc_ok;
    size_t alloc_fail;
    size_t free_ok;
    size_t free_err;
} pool_stats_t;

typedef struct {
    uint8_t     *base;
    size_t       block_size;
    size_t       stride;
    size_t       count;
    void        *free_head; /* intrusive list: link lives inside the free block's payload */
    pool_stats_t stats;
} pool_t;

/* storage must be POOL_ALIGN-aligned and static (or otherwise outlive the pool). Not thread/ISR safe. */
pool_status_t pool_init(pool_t *p, void *storage, size_t storage_size, size_t block_size);

/* O(1). Returns NULL when exhausted; never calls malloc. */
void *pool_alloc(pool_t *p);

/* O(1). A corrupted block is still reclaimed but the error is reported. */
pool_status_t pool_free(pool_t *p, void *block);

/* Validate guards of slot `idx` (free or allocated). */
pool_status_t pool_slot_check(const pool_t *p, size_t idx);

/* Walk all slots, return how many are corrupted. */
size_t pool_check_all(const pool_t *p);

const char *pool_status_str(pool_status_t s);

#endif
