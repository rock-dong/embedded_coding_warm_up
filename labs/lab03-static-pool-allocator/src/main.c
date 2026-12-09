/*
 * Lab 03 - Static pool allocator.
 *
 * Purpose: replace malloc in firmware with a fixed-block pool carved from a static array. Teaches
 * an intrusive free list, aligned payloads via the slot stride, canaries/state tags that catch
 * double free, bad pointers and buffer overflow/underrun, and why O(1) deterministic allocation
 * with no fragmentation and an explicit failure mode matters on MCUs (memory, stability, speed).
 *
 * Demos in this file (all share the global pool g_pool over g_storage: 32 blocks of 48 bytes):
 *   1. demo_basic      - init, alloc/free, stride, alignment, LIFO reuse, statistics.
 *   2. demo_exhaustion - drain the pool, see NULL, free one block and recover.
 *   3. demo_errors     - double free, invalid pointers, canary corruption, pool_check_all.
 *   4. demo_timing     - 20000 rounds of 32 alloc+free: pool vs malloc, average vs worst case.
 *
 * Run / debug (target lab03_static_pool_allocator), from the repo root D:\EmbeddedCCPlusPractise:
 *   cmake --build --preset debug --target lab03_static_pool_allocator
 *   .\build\debug\labs\lab03-static-pool-allocator\lab03_static_pool_allocator.exe
 *
 * Expected output: exit code 0 (in_use == 0 at the end = no leak). Demo 3 reports "double free",
 * "invalid pointer", "NULL argument" and the two canary errors. Timing numbers vary per run:
 * compare worst/avg, which is far smaller for the pool. Debugger: watch g_pool and
 * g_pool.free_head; view
 * g_storage in the Memory view for tags 0xA110CA7E / 0xF4EEF4EE, canaries and 0xDD poison.
 */
#include <inttypes.h>
#include <stdalign.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "pool.h"

#define BLOCK_SIZE  48u
#define BLOCK_COUNT 32u

/* The whole allocator lives in .bss: size is known at link time, no heap needed. */
static alignas(POOL_ALIGN) uint8_t g_storage[POOL_STORAGE(BLOCK_SIZE, BLOCK_COUNT)];
static pool_t g_pool;

/* Prints the pool counters (in use, high-water mark, alloc/free successes and failures). */
static void print_stats(const char *when)
{
    const pool_stats_t *s = &g_pool.stats;
    printf("  [%s] in_use=%zu high_water=%zu alloc_ok=%zu alloc_fail=%zu free_ok=%zu free_err=%zu\n",
           when, s->in_use, s->high_water, s->alloc_ok, s->alloc_fail, s->free_ok, s->free_err);
}

/*
 * Demo 1: shows stride (80) vs block_size (48), that payloads are 16-byte aligned and exactly one
 * stride apart, and that freeing b then allocating returns b again (LIFO intrusive free list).
 * Stats after 3 allocs: in_use=3 high_water=3; after freeing everything in_use=0.
 */
static void demo_basic(void)
{
    printf("== 1. Init and alloc/free ==\n");
    printf("  block_size=%zu stride=%zu blocks=%zu storage=%zu bytes (overhead %zu per block)\n",
           g_pool.block_size, g_pool.stride, g_pool.count, sizeof g_storage,
           g_pool.stride - g_pool.block_size);
    void *a = pool_alloc(&g_pool);
    void *b = pool_alloc(&g_pool);
    void *c = pool_alloc(&g_pool);
    printf("  a=%p b=%p c=%p\n", a, b, c);
    printf("  alignment of payloads to %u: %s\n", POOL_ALIGN,
           (((uintptr_t)a | (uintptr_t)b | (uintptr_t)c) & (POOL_ALIGN - 1u)) == 0u ? "ok" : "BAD");
    printf("  b - a = %td bytes (stride)\n", (uint8_t *)b - (uint8_t *)a);
    print_stats("after 3 allocs");
    pool_free(&g_pool, b);
    void *d = pool_alloc(&g_pool);
    printf("  freed b, new alloc returns %s (LIFO free list reuses it)\n", d == b ? "b" : "another block");
    pool_free(&g_pool, a);
    pool_free(&g_pool, c);
    pool_free(&g_pool, d);
    print_stats("all freed");
}

/*
 * Demo 2: allocates until the pool is empty (32 blocks), checks the next alloc returns NULL
 * (alloc_fail=1; the caller must handle it), frees one block to prove recovery, then drains it.
 */
static void demo_exhaustion(void)
{
    printf("\n== 2. Exhaustion handling ==\n");
    void *held[BLOCK_COUNT];
    size_t n = 0;
    void *p;
    while (n < BLOCK_COUNT && (p = pool_alloc(&g_pool)) != NULL) {
        held[n++] = p;
    }
    void *extra = pool_alloc(&g_pool);
    printf("  got %zu blocks, next alloc -> %s\n", n, extra == NULL ? "NULL (caller must handle it)" : "?!");
    print_stats("exhausted");
    pool_free(&g_pool, held[--n]);
    p = pool_alloc(&g_pool);
    printf("  after one free the pool recovers: alloc -> %s\n", p != NULL ? "ok" : "NULL");
    held[n++] = p;
    while (n > 0) {
        pool_free(&g_pool, held[--n]);
    }
    print_stats("drained");
}

/* Maps a payload pointer back to its slot number: skip the front guard, divide by the stride. */
static size_t slot_index(const uint8_t *payload)
{
    return (size_t)(payload - POOL_GUARD - g_storage) / g_pool.stride;
}

/*
 * Demo 3: deliberately misuses the pool. Double free, a pointer inside a block (b + 1), a stack
 * address and NULL are all rejected with a status code instead of corrupting the free list. Then
 * a one-byte overflow of b and underrun of c are caught by the canaries (pool_slot_check,
 * pool_check_all = 2) and reported again when those blocks are freed. d is left intact.
 * Canaries only detect writes that touch them; they cannot catch reads or writes that skip them.
 */
static void demo_errors(void)
{
    printf("\n== 3. Detecting misuse ==\n");
    uint8_t *a = pool_alloc(&g_pool);
    uint8_t *b = pool_alloc(&g_pool);
    uint8_t *c = pool_alloc(&g_pool);
    uint8_t *d = pool_alloc(&g_pool);

    printf("  free(a)           : %s\n", pool_status_str(pool_free(&g_pool, a)));
    printf("  free(a) again     : %s\n", pool_status_str(pool_free(&g_pool, a)));
    printf("  free(b + 1)       : %s\n", pool_status_str(pool_free(&g_pool, b + 1)));
    int stack_obj = 0;
    printf("  free(&stack_obj)  : %s\n", pool_status_str(pool_free(&g_pool, &stack_obj)));
    printf("  free(NULL)        : %s\n", pool_status_str(pool_free(&g_pool, NULL)));

    memset(b, 0x11, BLOCK_SIZE + 1u);        /* one byte past the end: hits the rear canary */
    c[-1] = 0x22;                            /* one byte before: hits the front canary */
    printf("  slot check b=%s | c=%s | d=%s\n", pool_status_str(pool_slot_check(&g_pool, slot_index(b))),
           pool_status_str(pool_slot_check(&g_pool, slot_index(c))),
           pool_status_str(pool_slot_check(&g_pool, slot_index(d))));
    printf("  pool_check_all -> %zu corrupted slot(s)\n", pool_check_all(&g_pool));
    printf("  free(b)           : %s\n", pool_status_str(pool_free(&g_pool, b)));
    printf("  free(c)           : %s\n", pool_status_str(pool_free(&g_pool, c)));
    printf("  free(d)           : %s\n", pool_status_str(pool_free(&g_pool, d)));
    printf("  pool_check_all -> %zu corrupted slot(s) after reclaim\n", pool_check_all(&g_pool));
    print_stats("after misuse");
}

/* Wall-clock time in nanoseconds (C11 timespec_get); only differences are meaningful. */
static double now_ns(void)
{
    struct timespec ts;
    timespec_get(&ts, TIME_UTC);
    return (double)ts.tv_sec * 1e9 + (double)ts.tv_nsec;
}

/* Frees in a shuffled order (7 is coprime with 32) so neither allocator gets a perfect LIFO pattern.
 * Maps 0..31 onto a permutation of 0..31, so every pointer is freed exactly once. */
static unsigned scatter(unsigned i)
{
    return (i * 7u) % BLOCK_COUNT;
}

/*
 * Demo 4: times 20000 rounds of "allocate 32 blocks, free them in scattered order" for the pool
 * and for malloc/free, tracking the average and worst round. Interview point: firmware cares
 * about the worst case; the pool's worst/avg ratio stays small while malloc's can spike.
 * Numbers differ per run/machine; 'sink' (volatile) stops the compiler optimising the loops away.
 */
static void demo_timing(void)
{
    enum { ROUNDS = 20000 };
    void *ptrs[BLOCK_COUNT];
    volatile uintptr_t sink = 0;
    double pool_total = 0, pool_worst = 0, heap_total = 0, heap_worst = 0;

    for (int r = 0; r < ROUNDS; r++) {
        double t0 = now_ns();
        for (unsigned i = 0; i < BLOCK_COUNT; i++) {
            ptrs[i] = pool_alloc(&g_pool);
            sink += (uintptr_t)ptrs[i];
        }
        for (unsigned i = 0; i < BLOCK_COUNT; i++) {
            (void)pool_free(&g_pool, ptrs[scatter(i)]);
        }
        double dt = now_ns() - t0;
        pool_total += dt;
        pool_worst = dt > pool_worst ? dt : pool_worst;
    }
    for (int r = 0; r < ROUNDS; r++) {
        double t0 = now_ns();
        for (unsigned i = 0; i < BLOCK_COUNT; i++) {
            ptrs[i] = malloc(BLOCK_SIZE);
            sink += (uintptr_t)ptrs[i];
        }
        for (unsigned i = 0; i < BLOCK_COUNT; i++) {
            free(ptrs[scatter(i)]);
        }
        double dt = now_ns() - t0;
        heap_total += dt;
        heap_worst = dt > heap_worst ? dt : heap_worst;
    }
    (void)sink;
    printf("\n== 4. Determinism: pool vs malloc (%d rounds of %u alloc+free) ==\n", ROUNDS, BLOCK_COUNT);
    printf("  pool  : avg %8.0f ns/round, worst %9.0f ns, worst/avg = %.1f\n", pool_total / ROUNDS,
           pool_worst, pool_worst / (pool_total / ROUNDS));
    printf("  malloc: avg %8.0f ns/round, worst %9.0f ns, worst/avg = %.1f\n", heap_total / ROUNDS,
           heap_worst, heap_worst / (heap_total / ROUNDS));
    printf("  (-O0 debug build with guard checks; compare the worst/avg spread, not absolute speed)\n");
    printf("  Pool: no fragmentation, bounded latency, failure is explicit. malloc: none of these.\n");
}

/*
 * Initialises the pool over g_storage, runs the four demos and returns 1 on init failure or if
 * any block is still in use at the end (leak check), otherwise 0.
 */
int main(void)
{
    pool_status_t st = pool_init(&g_pool, g_storage, sizeof g_storage, BLOCK_SIZE);
    if (st != POOL_OK) {
        printf("pool_init failed: %s\n", pool_status_str(st));
        return 1;
    }
    demo_basic();
    demo_exhaustion();
    demo_errors();
    demo_timing();
    return g_pool.stats.in_use == 0u ? 0 : 1; /* leak check */
}
