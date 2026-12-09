/*
 * Lab 04 - Ring buffer and SPSC queue.
 *
 * Purpose: build the byte FIFO every UART/DMA driver needs. Teaches power-of-two capacity with
 * mask indexing, free-running head/tail counters (full vs empty without wasting a slot), an
 * explicit overflow policy (reject vs overwrite), bulk copy across the wrap point, and a
 * lock-free single-producer/single-consumer queue using C11 atomics (release/acquire). Matters
 * for ISR-to-main data passing (stability), static memory and O(1) lock-free speed.
 *
 * Demos in this file:
 *   1. demo_basic     - rejects a non-power-of-two capacity, full/empty states, index wrap.
 *   2. demo_policy    - RB_REJECT keeps the oldest bytes, RB_OVERWRITE keeps the newest.
 *   3. demo_bulk_wrap - rb_write/rb_read of 12/14 bytes that wrap around the buffer end.
 *   4. demo_spsc      - producer and consumer pthreads pass 1,000,000 bytes through the queue.
 *
 * Run / debug (target lab04_ring_buffer_spsc), from the repo root D:\EmbeddedCCPlusPractise:
 *   cmake --build --preset debug --target lab04_ring_buffer_spsc
 *   .\build\debug\labs\lab04-ring-buffer-spsc\lab04_ring_buffer_spsc.exe
 *
 * Expected output: exit code 0 and "PASS: no bytes lost or reordered" (received=1000000,
 * mismatches=0); throughput varies per run. Needs MinGW-w64 with POSIX threads. Debugger: while
 * stepping demo_basic watch rb.head, rb.tail, rb.head & rb.mask and *rb.buf@8.
 */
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

/* Prints head/tail counters and derived count, free space, empty/full flags of a ring buffer. */
static void dump_rb(const char *label, const rb_t *rb)
{
    printf("  %-22s head=%zu tail=%zu count=%zu space=%zu empty=%d full=%d\n", label, rb->head, rb->tail,
           rb_count(rb), rb_space(rb), rb_is_empty(rb), rb_is_full(rb));
}

/*
 * Demo 1: capacity 6 is refused (must be a power of two); capacity 8 uses all 8 slots because
 * head/tail are free-running counters (full: count=8, 9th put rejected). After 5 gets and 2 puts
 * head=10, tail=5 but the physical indices are head&mask=2, tail&mask=5, so the data wrapped.
 */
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

/*
 * Demo 2: writes 12 bytes into a capacity-8 buffer under each policy. REJECT stores "abcdefgh" and
 * counts 4 rejected; OVERWRITE ends up holding "efghijkl" and counts 4 overwritten.
 * Interview point: reject suits commands, overwrite suits logging/sensor streams; count the loss.
 */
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

/*
 * Demo 3: in a 16-byte buffer, write 12, read 10, then write 12 more: the second write starts at
 * index 12 (4 bytes at the end, 8 at the start), i.e. at most two memcpy calls. Reading back 14
 * bytes must return 10, 11 then the 12 input bytes in order. Interview point: the wrap point.
 */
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

/* Shared by the SPSC threads; each side owns its own ctx, only the queue and flag are shared. */
typedef struct {
    spsc_t *q;
    atomic_bool *producer_done;
    size_t mismatches;
    size_t received;
} thread_ctx_t;

/* Both sides regenerate the same pseudo-random byte stream, so order and content are verifiable.
 * Simple LCG (Numerical Recipes constants); the high byte of the state is the output. */
static uint8_t next_byte(uint32_t *state)
{
    *state = *state * 1664525u + 1013904223u;
    return (uint8_t)(*state >> 24);
}

/*
 * Producer thread (the only writer of the queue head): sends TOTAL_BYTES in random chunks of
 * 1..CHUNK_MAX bytes. A partial or zero write (queue full) is retried with sched_yield, so
 * nothing is dropped. Finally publishes producer_done with a release store.
 */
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

/*
 * Consumer thread (the only reader, owns the queue tail): reads random-sized chunks, compares each
 * byte with the regenerated stream and counts mismatches. It stops once the producer is done
 * (acquire load, pairs with the producer's release store) and the queue is empty.
 */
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

/* Wall-clock time in seconds (C11 timespec_get), used to measure the SPSC transfer. */
static double now_s(void)
{
    struct timespec ts;
    timespec_get(&ts, TIME_UTC);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

/*
 * Demo 4: starts a consumer and a producer thread on a 1024-byte lock-free SPSC queue, joins
 * both, and checks received == TOTAL_BYTES, no mismatches and an empty queue. Prints throughput.
 * Interview point: release/acquire on head/tail gives safe hand-off without locks or volatile.
 * Returns 0 on PASS, 1 on failure (init, thread creation, or lost/reordered bytes).
 */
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

/* Runs the three single-threaded demos, then the SPSC thread test (its result is the exit code). */
int main(void)
{
    demo_basic();
    demo_policy();
    demo_bulk_wrap();
    return demo_spsc();
}
