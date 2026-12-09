/*
 * Lab 07 - simulated IRQ, workqueue, wait queue and locks (pthreads + C11 atomics)
 *
 * PURPOSE: teaches concurrency in drivers: why interrupt handling is split into a fast top
 * half and a slow bottom half, and how shared data is protected. Interview/stability points:
 * data races (volatile is not atomic), spinlock vs mutex vs atomic cost, workqueue coalescing,
 * lost wake-ups, lock-free SPSC ring, clean shutdown without leaked threads. Memory: all
 * storage is static, nothing is allocated in the interrupt path. Performance: ISR latency.
 *
 * DEMOS: [1] four threads increment a shared counter unprotected, then with spinlock, mutex
 * and atomic. [2] a simulated sensor raises interrupts; sensor_isr (top half) copies the
 * register into a ring and calls queue_work; sensor_bh (bottom half) drains the ring in a
 * worker thread; main waits with wait_event_timeout, then checks counts, order and data.
 *
 * RUN (from repo root D:\EmbeddedCCPlusPractise):
 *   cmake --preset debug
 *   cmake --build --preset debug --target lab07_sim_irq_workqueue
 *   .\build\debug\labs\lab07-sim-irq-workqueue\lab07_sim_irq_workqueue.exe
 * DEBUG: pick lab07_sim_irq_workqueue in CMake Tools, F5 (gdb). Break in sensor_isr and
 * sensor_bh, use the Threads view, watch g_sensor.ring.head/tail and g_sensor.work.pending.
 *
 * EXPECT: [1] unprotected counter loses updates and varies per run (may be exact by luck);
 * spinlock/mutex/atomic are always exact. [2] processed + dropped == raised, "samples in
 * order", latency lines (timing varies), no leaked threads, then "ALL OK (0 failed checks)".
 */
#include <inttypes.h>
#include <stdio.h>

#include "irq_sim.h"
#include "workqueue.h"

static int g_failures;

/* Test helper: prints one check line and counts a failure when the condition is false. */
static void check(const char *what, bool ok)
{
    printf("  check: %-52s %s\n", what, ok ? "ok" : "FAILED");
    if (!ok) {
        g_failures++;
    }
}

/* ---------- part 1: data race vs locks ---------- */

enum { RACE_THREADS = 4, RACE_ITERS = 250000 };
enum race_mode { MODE_RACY, MODE_SPIN, MODE_MUTEX, MODE_ATOMIC };

static volatile unsigned long g_racy; /* volatile forces real loads/stores but is NOT atomic */
static unsigned long g_guarded;
static atomic_ulong g_atomic;
static spinlock_t g_spin = { ATOMIC_FLAG_INIT };
static pthread_mutex_t g_mutex = PTHREAD_MUTEX_INITIALIZER;

/*
 * Thread body for part 1: increments the shared counter selected by *arg RACE_ITERS times.
 * Only MODE_RACY is a data race (g_racy++ is a non-atomic read-modify-write); the other
 * modes protect the same increment with a spinlock, a mutex or an atomic add.
 */
static void *race_main(void *arg)
{
    enum race_mode mode = *(const enum race_mode *)arg;
    for (unsigned i = 0; i < RACE_ITERS; i++) {
        switch (mode) {
        case MODE_RACY:
            g_racy++; /* load, add, store: two threads can both load the same old value */
            break;
        case MODE_SPIN:
            spin_lock(&g_spin);
            g_guarded++;
            spin_unlock(&g_spin);
            break;
        case MODE_MUTEX:
            pthread_mutex_lock(&g_mutex);
            g_guarded++;
            pthread_mutex_unlock(&g_mutex);
            break;
        case MODE_ATOMIC:
            atomic_fetch_add(&g_atomic, 1);
            break;
        }
    }
    return NULL;
}

/*
 * Resets all counters, runs RACE_THREADS race_main threads in the given mode, joins them and
 * returns the final counter value; *ms receives the elapsed wall time. Compare to
 * RACE_THREADS * RACE_ITERS to see lost updates.
 */
static unsigned long run_race(enum race_mode mode, double *ms)
{
    pthread_t th[RACE_THREADS];
    g_racy = 0;
    g_guarded = 0;
    atomic_store(&g_atomic, 0);
    uint64_t t0 = now_ns();
    for (int i = 0; i < RACE_THREADS; i++) {
        if (kthread_run(&th[i], race_main, &mode) != 0) {
            th[i] = th[0]; /* unreachable in practice; keeps the join loop simple */
        }
    }
    for (int i = 0; i < RACE_THREADS; i++) {
        kthread_stop(th[i]);
    }
    *ms = (double)(now_ns() - t0) / 1e6;
    return mode == MODE_RACY ? g_racy : mode == MODE_ATOMIC ? atomic_load(&g_atomic) : g_guarded;
}

/*
 * Demo [1]: three runs of the unprotected counter (informational: lost updates vary, not
 * checked), then spinlock, mutex and atomic, each of which must equal the expected total.
 * Compare the ms columns for the cost of each primitive.
 */
static void demo_race(void)
{
    static const char *const names[] = { "unprotected", "spinlock", "mutex", "atomic" };
    const unsigned long expected = (unsigned long)RACE_THREADS * RACE_ITERS;
    printf("[1] shared counter, %d threads x %d increments, expected %lu\n", RACE_THREADS, RACE_ITERS, expected);
    for (int run = 0; run < 3; run++) {
        double ms;
        unsigned long got = run_race(MODE_RACY, &ms);
        printf("  %-11s run %d: %8lu (lost %lu) %.1f ms\n", names[0], run, got, expected - got, ms);
    }
    printf("  (non-deterministic: the result changes between runs, and may be exact by luck)\n");
    for (int m = MODE_SPIN; m <= MODE_ATOMIC; m++) {
        double ms;
        unsigned long got = run_race((enum race_mode)m, &ms);
        printf("  %-11s       : %8lu (lost %lu) %.1f ms\n", names[m], got, expected - got, ms);
        check(names[m], got == expected);
    }
}

/* ---------- part 2: IRQ top half -> workqueue bottom half ---------- */

/* Latency statistics in nanoseconds: min/max/sum and sample count (avg = total / n). */
struct lat {
    uint64_t min, max, total;
    unsigned n;
};

/* Adds one latency sample; the first sample initialises min. */
static void lat_add(struct lat *l, uint64_t v)
{
    if (l->n == 0 || v < l->min) {
        l->min = v;
    }
    if (v > l->max) {
        l->max = v;
    }
    l->total += v;
    l->n++;
}

/* Prints min/avg/max of a latency record in microseconds; prints nothing if it is empty. */
static void lat_print(const char *name, const struct lat *l)
{
    if (l->n == 0) {
        return;
    }
    printf("  %-34s min %7.1f  avg %7.1f  max %7.1f us\n", name, (double)l->min / 1e3,
           (double)l->total / l->n / 1e3, (double)l->max / 1e3);
}

/*
 * Per-device state of the simulated sensor: hardware model, SPSC ring between top and bottom
 * half, work item + workqueue, wait queue for "bottom half caught up", and counters.
 */
struct sensor_dev {
    struct sim_hw hw;
    struct irq_ring ring;
    struct work_struct work;
    struct workqueue_struct wq;
    wait_queue_head_t done_wq;
    atomic_uint seq, processed, dropped, coalesced;
    /* below: touched only by the bottom half; read by main after the worker is joined */
    uint64_t sum;
    uint32_t checksum, last_seq;
    unsigned out_of_order;
    struct lat top_lat, total_lat;
};

static struct sensor_dev g_sensor; /* static storage: nothing to allocate in the interrupt path */

/*
 * Top half: runs in "interrupt context". No printf, no malloc, no blocking, no heavy loops.
 * Timestamps the interrupt, reads the "hardware" register, pushes a sample (a full ring is a
 * counted drop, never a wait) and queues the bottom half. queue_work returning false means
 * the work is already pending (coalescing), which is fine because the bottom half drains all.
 */
static irqreturn_t sensor_isr(int irq, void *dev_id)
{
    (void)irq;
    struct sensor_dev *d = dev_id;
    struct irq_sample s;
    s.t_top = now_ns();
    s.t_raise = atomic_load(&d->hw.t_raise_ns);
    s.value = atomic_load(&d->hw.data); /* read the "hardware" register */
    s.seq = atomic_fetch_add(&d->seq, 1) + 1;
    if (!irq_ring_push(&d->ring, &s)) {
        atomic_fetch_add(&d->dropped, 1);
    }
    if (!queue_work(&d->wq, &d->work)) {
        atomic_fetch_add(&d->coalesced, 1); /* work already pending: it will see this sample too */
    }
    return IRQ_HANDLED;
}

/* Simulates expensive processing (fixed 20000-iteration mixing loop) that must not run in the ISR. */
static uint32_t heavy_filter(uint32_t v)
{
    uint32_t x = v;
    for (unsigned i = 0; i < 20000; i++) {
        x = x * 1664525u + 1013904223u;
        x ^= x >> 13;
    }
    return x;
}

/*
 * Bottom half: runs in the worker thread, may be slow and may sleep. Drains the whole ring
 * (work may have been coalesced), filters each sample, checks sequence order, records latency
 * from hardware raise, and finally wakes the waiter in demo_irq. container_of recovers the
 * device from the embedded work_struct.
 */
static void sensor_bh(struct work_struct *work)
{
    struct sensor_dev *d = container_of(work, struct sensor_dev, work);
    struct irq_sample s;
    while (irq_ring_pop(&d->ring, &s)) {
        d->checksum ^= heavy_filter(s.value);
        d->sum += s.value;
        if (s.seq <= d->last_seq) {
            d->out_of_order++;
        }
        d->last_seq = s.seq;
        uint64_t done = now_ns();
        lat_add(&d->top_lat, s.t_top - s.t_raise);
        lat_add(&d->total_lat, done - s.t_raise);
        atomic_fetch_add(&d->processed, 1);
    }
    wake_up(&d->done_wq);
}

/*
 * Demo [2]: sets up the ring, work item, wait queue, workqueue and IRQ line 0, starts the
 * interrupt source (paced + burst interrupts), waits until processed + dropped covers all
 * raised interrupts, then tears down in order (free_irq, flush, destroy). Checks counts,
 * ordering, data sum (when nothing dropped) and that no interrupt is handled after free_irq.
 * Latency numbers vary per run.
 */
static void demo_irq(void)
{
    struct sensor_dev *d = &g_sensor;
    struct irq_source src = { .hw = &d->hw, .irq = 0, .paced = 16, .burst = 8, .period_us = 1000 };
    const unsigned total = irq_source_total(&src);

    printf("\n[2] simulated IRQ: top half -> ring -> workqueue bottom half (%u interrupts)\n", total);
    printf("  ring %zu bytes, sensor_dev %zu bytes, all static\n", sizeof d->ring, sizeof *d);
    irq_ring_init(&d->ring);
    INIT_WORK(&d->work, sensor_bh);
    init_waitqueue_head(&d->done_wq);
    check("create_workqueue", create_workqueue(&d->wq, "sensor_wq") == 0);
    check("request_irq", request_irq(0, sensor_isr, "sensor", d) == 0);
    check("request_irq on same line is -EBUSY", request_irq(0, sensor_isr, "dup", d) == IRQ_ERR_BUSY);

    check("start irq source", irq_source_start(&src) == 0);
    irq_source_join(&src); /* the device has raised everything */

    bool ok;
    wait_event_timeout(&d->done_wq, atomic_load(&d->processed) + atomic_load(&d->dropped) >= total, 5000, ok);
    check("bottom half caught up (wait_event)", ok);

    /* free_irq first so no new interrupt queues work; then flush the pending work and join. */
    free_irq(0, d);
    flush_workqueue(&d->wq);
    unsigned runs = d->wq.executed;
    destroy_workqueue(&d->wq);
    destroy_waitqueue_head(&d->done_wq);

    unsigned processed = atomic_load(&d->processed);
    unsigned dropped = atomic_load(&d->dropped);
    printf("  interrupts %u, processed %u, dropped %u, work runs %u, coalesced queue_work %u\n", total, processed,
           dropped, runs, atomic_load(&d->coalesced));
    lat_print("raise -> top half starts", &d->top_lat);
    lat_print("raise -> bottom half done", &d->total_lat);

    uint64_t expect_sum = 0;
    for (unsigned i = 1; i <= total; i++) {
        expect_sum += irq_source_value(i);
    }
    check("processed + dropped == raised", processed + dropped == total);
    check("samples in order", d->out_of_order == 0);
    check("data intact (sum of values)", dropped != 0 || d->sum == expect_sum);
    check("no interrupt handled after free_irq", irq_dispatch(0) == IRQ_NONE);
}

/* Runs demos [1] and [2], verifies all worker threads were joined; returns 0 if all checks pass. */
int main(void)
{
    printf("Lab 07: simulated IRQ, workqueue, wait queue and locks\n\n");
    demo_race();
    demo_irq();
    printf("\nthreads still alive: %d\n", kthreads_alive());
    check("no leaked threads", kthreads_alive() == 0);
    printf("%s (%d failed checks)\n", g_failures == 0 ? "ALL OK" : "FAILED", g_failures);
    return g_failures == 0 ? 0 : 1;
}
