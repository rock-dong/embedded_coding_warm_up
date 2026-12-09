#include "pool.h"

#include <string.h>

#define TAG_FREE   0xF4EEF4EEu
#define TAG_ALLOC  0xA110CA7Eu
#define CANARY_FRONT 0xA5u
#define CANARY_REAR  0x5Au
#define POISON_FREE  0xDDu

static uint8_t *slot_at(const pool_t *p, size_t idx)
{
    return p->base + idx * p->stride;
}

static size_t rear_len(const pool_t *p)
{
    return p->stride - POOL_GUARD - p->block_size;
}

static uint32_t tag_get(const uint8_t *slot)
{
    uint32_t t;
    memcpy(&t, slot, sizeof t);
    return t;
}

static void tag_set(uint8_t *slot, uint32_t t)
{
    memcpy(slot, &t, sizeof t);
}

static void next_set(void *payload, void *next)
{
    memcpy(payload, &next, sizeof next);
}

static void *next_get(const void *payload)
{
    void *next;
    memcpy(&next, payload, sizeof next);
    return next;
}

static int fill_is(const uint8_t *p, size_t n, uint8_t v)
{
    for (size_t i = 0; i < n; i++) {
        if (p[i] != v) {
            return 0;
        }
    }
    return 1;
}

static void stamp_guards(const pool_t *p, uint8_t *slot)
{
    memset(slot + sizeof(uint32_t), CANARY_FRONT, POOL_GUARD - sizeof(uint32_t));
    memset(slot + POOL_GUARD + p->block_size, CANARY_REAR, rear_len(p));
}

static pool_status_t guards_check(const pool_t *p, const uint8_t *slot)
{
    if (!fill_is(slot + sizeof(uint32_t), POOL_GUARD - sizeof(uint32_t), CANARY_FRONT)) {
        return POOL_ERR_CORRUPT_FRONT;
    }
    if (!fill_is(slot + POOL_GUARD + p->block_size, rear_len(p), CANARY_REAR)) {
        return POOL_ERR_CORRUPT_REAR;
    }
    return POOL_OK;
}

pool_status_t pool_init(pool_t *p, void *storage, size_t storage_size, size_t block_size)
{
    if (p == NULL || storage == NULL) {
        return POOL_ERR_NULL;
    }
    size_t stride = POOL_STRIDE(block_size);
    if (block_size < sizeof(void *) || ((uintptr_t)storage & (POOL_ALIGN - 1u)) != 0u ||
        storage_size < stride) {
        return POOL_ERR_CONFIG;
    }
    memset(p, 0, sizeof *p);
    p->base = storage;
    p->block_size = block_size;
    p->stride = stride;
    p->count = storage_size / stride;

    /* Build the free list back to front so allocation order is ascending addresses. */
    for (size_t i = p->count; i-- > 0;) {
        uint8_t *slot = slot_at(p, i);
        tag_set(slot, TAG_FREE);
        stamp_guards(p, slot);
        memset(slot + POOL_GUARD, POISON_FREE, block_size);
        next_set(slot + POOL_GUARD, p->free_head);
        p->free_head = slot + POOL_GUARD;
    }
    return POOL_OK;
}

void *pool_alloc(pool_t *p)
{
    if (p == NULL) {
        return NULL;
    }
    if (p->free_head == NULL) {
        p->stats.alloc_fail++;
        return NULL;
    }
    uint8_t *payload = p->free_head;
    uint8_t *slot = payload - POOL_GUARD;
    if (tag_get(slot) != TAG_FREE) { /* write-after-free hit the list: stop handing out blocks */
        p->free_head = NULL;
        p->stats.alloc_fail++;
        return NULL;
    }
    p->free_head = next_get(payload);
    tag_set(slot, TAG_ALLOC);
    p->stats.alloc_ok++;
    if (++p->stats.in_use > p->stats.high_water) {
        p->stats.high_water = p->stats.in_use;
    }
    return payload;
}

pool_status_t pool_free(pool_t *p, void *block)
{
    if (p == NULL || block == NULL) {
        return POOL_ERR_NULL;
    }
    uintptr_t off = (uintptr_t)block - (uintptr_t)p->base;
    if ((uintptr_t)block < (uintptr_t)p->base || off >= p->count * p->stride ||
        off % p->stride != POOL_GUARD) {
        p->stats.free_err++;
        return POOL_ERR_INVALID_PTR;
    }
    uint8_t *slot = (uint8_t *)block - POOL_GUARD;
    uint32_t tag = tag_get(slot);
    if (tag == TAG_FREE) {
        p->stats.free_err++;
        return POOL_ERR_DOUBLE_FREE;
    }
    pool_status_t st = (tag == TAG_ALLOC) ? guards_check(p, slot) : POOL_ERR_CORRUPT_FRONT;

    /* Reclaim even if corrupted so the pool keeps working; the caller learns via `st`. */
    stamp_guards(p, slot);
    tag_set(slot, TAG_FREE);
    memset(block, POISON_FREE, p->block_size);
    next_set(block, p->free_head);
    p->free_head = block;
    p->stats.in_use--;
    if (st == POOL_OK) {
        p->stats.free_ok++;
    } else {
        p->stats.free_err++;
    }
    return st;
}

pool_status_t pool_slot_check(const pool_t *p, size_t idx)
{
    if (p == NULL || idx >= p->count) {
        return POOL_ERR_INVALID_PTR;
    }
    const uint8_t *slot = slot_at(p, idx);
    uint32_t tag = tag_get(slot);
    if (tag != TAG_FREE && tag != TAG_ALLOC) {
        return POOL_ERR_CORRUPT_FRONT;
    }
    return guards_check(p, slot);
}

size_t pool_check_all(const pool_t *p)
{
    size_t bad = 0;
    for (size_t i = 0; p != NULL && i < p->count; i++) {
        if (pool_slot_check(p, i) != POOL_OK) {
            bad++;
        }
    }
    return bad;
}

const char *pool_status_str(pool_status_t s)
{
    switch (s) {
    case POOL_OK:                 return "OK";
    case POOL_ERR_CONFIG:         return "bad configuration";
    case POOL_ERR_NULL:           return "NULL argument";
    case POOL_ERR_INVALID_PTR:    return "invalid pointer";
    case POOL_ERR_DOUBLE_FREE:    return "double free";
    case POOL_ERR_CORRUPT_FRONT:  return "front canary corrupted (underrun)";
    case POOL_ERR_CORRUPT_REAR:   return "rear canary corrupted (overflow)";
    }
    return "unknown";
}
