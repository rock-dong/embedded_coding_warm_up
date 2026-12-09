#define _POSIX_C_SOURCE 200809L
#include <inttypes.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "ringbuf.h"
#include "spsc.h"

#define TOTAL_BYTES 1000000u
#define SPSC_CAPACITY 1024u
#define CHUNK_MAX 64u

static void dump_rb(const char *label, const rb_t *rb)
{
    printf("  %-22s head=%zu tail=%zu count=%zu space=%zu empty=%d full=%d\n", label, rb->head, rb->tail,
           rb_count(rb), rb_space(rb), rb_is_empty(rb), rb_is_full(rb));
}

static void demo_basic(void)
{
    uint8_t storage[8];
    rb_t rb;
    uint8_t b = 0;
    printf("== 1. Basic put/get, full vs empty ==\n");
    printf("  init with capacity 6 (not a power of two): %s\n",
           rb_init(&rb, storage, 6u, RB_REJECT) ? "accepted?!" : "rejected");
    if (!rb_init(&rb, storage, sizeof storage, RB_REJECT)) {
        return;
    }
    dump_rb("empty", &rb);
    for (uint8_t i = 0; i < 8u; i++) {
        (void)rb_put(&rb, (uint8_t)('A' + i));
    }
    dump_rb("after 8 puts", &rb);
    bool accepted = rb_put(&rb, 'X');
    printf("  9th put -> %s (rejected=%zu)\n", accepted ? "accepted?!" : "refused", rb.rejected);
    for (int i = 0; i < 5; i++) {
        (void)rb_get(&rb, &b);
    }
    (void)rb_put(&rb, 'I');
    (void)rb_put(&rb, 'J');
    dump_rb("5 gets, 2 puts", &rb);
    printf("  physical index of head=%zu, tail=%zu (wrapped, masked with 0x%zX)\n", rb.head & rb.mask,
           rb.tail & rb.mask, rb.mask);
}

static void demo_policy(void)
{
    uint8_t storage[8];
    uint8_t out[16];
    const uint8_t data[12] = {'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l'};
    rb_t rb;
    printf("\n== 2. Overflow policy: write 12 bytes into capacity 8 ==\n");
    for (int pol = 0; pol < 2; pol++) {
        if (!rb_init(&rb, storage, sizeof storage, pol == 0 ? RB_REJECT : RB_OVERWRITE)) {
            return;
        }
        size_t w = rb_write(&rb, data, sizeof data);
        size_t r = rb_read(&rb, out, sizeof out);
        printf("  %-10s accepted=%zu rejected=%zu overwritten=%zu -> read \"%.*s\"\n",
               pol == 0 ? "REJECT" : "OVERWRITE", w, rb.rejected, rb.overwritten, (int)r, (const char *)out);
    }
    printf("  REJECT keeps the oldest data (commands), OVERWRITE keeps the newest (sensor/log data).\n");
}

static void demo_bulk_wrap(void)
{
    uint8_t storage[16];
    uint8_t in[12];
    uint8_t out[16];
    rb_t rb;
    printf("\n== 3. Bulk write/read across the wrap point ==\n");
    if (!rb_init(&rb, storage, sizeof storage, RB_REJECT)) {
        return;
    }
    for (size_t i = 0; i < sizeof in; i++) {
        in[i] = (uint8_t)i;
    }
    (void)rb_write(&rb, in, 12u);
    (void)rb_read(&rb, out, 10u);
    dump_rb("write 12, read 10", &rb);
    (void)rb_write(&rb, in, 12u); /* starts at index 12: 4 bytes at the end, 8 at the start */
    dump_rb("write 12 (wraps)", &rb);
    size_t n = rb_read(&rb, out, sizeof out);
    int ok = (n == 14u) && out[0] == 10u && out[1] == 11u && memcmp(out + 2, in, 12u) == 0;
    printf("  read %zu bytes in order across the wrap: %s\n", n, ok ? "ok" : "MISMATCH");
}

typedef struct {
    spsc_t *q;
    atomic_bool *producer_done;
    size_t mismatches;
    size_t received;
} thread_ctx_t;

/* Both sides regenerate the same pseudo-random byte stream, so order and content are verifiable. */
static uint8_t next_byte(uint32_t *state)
{
    *state = *state * 1664525u + 1013904223u;
    return (uint8_t)(*state >> 24);
}

static void *producer_main(void *arg)
{
    thread_ctx_t *ctx = arg;
    uint32_t data_rng = 1u;
    uint32_t size_rng = 99u;
    uint8_t chunk[CHUNK_MAX];
    size_t sent = 0;
    while (sent < TOTAL_BYTES) {
        size_t n = 1u + (next_byte(&size_rng) % CHUNK_MAX);
        if (n > TOTAL_BYTES - sent) {
            n = TOTAL_BYTES - sent;
        }
        for (size_t i = 0; i < n; i++) {
            chunk[i] = next_byte(&data_rng);
        }
        for (size_t off = 0; off < n;) {
            size_t w = spsc_write(ctx->q, chunk + off, n - off);
            if (w == 0u) {
                sched_yield(); /* queue full: back-pressure instead of dropping */
            }
            off += w;
        }
        sent += n;
    }
    atomic_store_explicit(ctx->producer_done, true, memory_order_release);
    return NULL;
}

static void *consumer_main(void *arg)
{
    thread_ctx_t *ctx = arg;
    uint32_t data_rng = 1u;
    uint32_t size_rng = 12345u;
    uint8_t buf[CHUNK_MAX];
    while (ctx->received < TOTAL_BYTES) {
        size_t want = 1u + (next_byte(&size_rng) % CHUNK_MAX);
        size_t n = spsc_read(ctx->q, buf, want);
        if (n == 0u) {
            if (atomic_load_explicit(ctx->producer_done, memory_order_acquire) && spsc_count(ctx->q) == 0u) {
                break; /* producer finished and queue drained: bytes were lost if we are short */
            }
            sched_yield();
            continue;
        }
        for (size_t i = 0; i < n; i++) {
            if (buf[i] != next_byte(&data_rng)) {
                ctx->mismatches++;
            }
        }
        ctx->received += n;
    }
    return NULL;
}

static double now_s(void)
{
    struct timespec ts;
    timespec_get(&ts, TIME_UTC);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static int demo_spsc(void)
{
    static uint8_t storage[SPSC_CAPACITY];
    static spsc_t q;
    atomic_bool done;
    thread_ctx_t prod = {&q, &done, 0, 0};
    thread_ctx_t cons = {&q, &done, 0, 0};
    pthread_t tp, tc;

    printf("\n== 4. SPSC queue, two threads, %u bytes, capacity %u ==\n", TOTAL_BYTES, SPSC_CAPACITY);
    atomic_init(&done, false);
    if (!spsc_init(&q, storage, sizeof storage)) {
        return 1;
    }
    double t0 = now_s();
    if (pthread_create(&tc, NULL, consumer_main, &cons) != 0 ||
        pthread_create(&tp, NULL, producer_main, &prod) != 0) {
        printf("  pthread_create failed\n");
        return 1;
    }
    pthread_join(tp, NULL);
    pthread_join(tc, NULL);
    double dt = now_s() - t0;

    int ok = cons.received == TOTAL_BYTES && cons.mismatches == 0u && spsc_count(&q) == 0u;
    printf("  received=%zu mismatches=%zu left_in_queue=%zu\n", cons.received, cons.mismatches,
           spsc_count(&q));
    printf("  %.3f s, %.1f MB/s -> %s\n", dt, (double)TOTAL_BYTES / dt / 1e6,
           ok ? "PASS: no bytes lost or reordered" : "FAIL");
    return ok ? 0 : 1;
}

int main(void)
{
    demo_basic();
    demo_policy();
    demo_bulk_wrap();
    return demo_spsc();
}
