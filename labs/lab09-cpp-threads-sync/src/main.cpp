/*
 * Lab 09: std::thread synchronisation. Every demo is bounded and the program always terminates.
 *
 * PURPOSE: the core concurrency topics asked in embedded/RTOS interviews: producer/consumer with
 * back-pressure and clean shutdown (stability, bounded RAM), a fixed thread pool, data races and
 * what mutex/atomic/no-sharing cost (performance), lock-order deadlock and how to detect or avoid
 * it, and release/acquire publication of plain data (memory ordering).
 *
 * DEMOS: 1 bounded BlockingQueue, 2 ThreadPool, 3 racy counter vs mutex vs atomic vs local merge,
 * 4 deadlock via timed try_lock_for, fixed with std::scoped_lock, 5 release/acquire hand-off.
 *
 * RUN / DEBUG: target lab09_cpp_threads_sync, exe
 *   build\debug\labs\lab09-cpp-threads-sync\lab09_cpp_threads_sync.exe
 * Run it from the repo root D:\EmbeddedCCPlusPractise. In gdb use "info threads" and
 * "thread apply all bt" to see where each thread waits.
 *
 * EXPECTED OUTPUT: [PASS]/[FAIL] lines per demo, a timing table in demo 3 (the racy variant
 * usually loses updates; the others lose none) and a final "ALL OK (0 failed checks, N ms total)".
 * Exit code 0 on success. Timings vary per machine and build type.
 */
#include <atomic>
#include <chrono>
#include <cstdio>
#include <mutex>
#include <thread>
#include <vector>

#include "blocking_queue.hpp"
#include "stopwatch.hpp"
#include "thread_pool.hpp"

using namespace lab09;
using namespace std::chrono_literals;

/* Failed-check counter; main() turns it into the process exit code. */
static int g_failures = 0;
/* Prints [PASS]/[FAIL] with the expression text and counts failures (does not abort). */
#define CHECK(cond)                                                \
    do {                                                           \
        const bool ok_ = (cond);                                   \
        std::printf("  [%s] %s\n", ok_ ? "PASS" : "FAIL", #cond);  \
        if (!ok_) ++g_failures;                                    \
    } while (0)

// ------------------------------------------------ 1. producer / consumer
/*
 * 2 producers push 1..5000 each into a queue of capacity 8 while 2 consumers pop: full queue
 * blocks producers (back-pressure). After the producers join, close() lets consumers drain and
 * exit (pop returns false). Sum and count must match exactly (no lost or duplicated items).
 * Then pop_for on an empty queue times out after ~50 ms instead of hanging, and push after
 * close() is refused.
 */
static void demo_producer_consumer() {
    std::puts("== 1. Producer/consumer on a bounded blocking queue ==");
    constexpr int kProducers = 2, kConsumers = 2, kItems = 5000;
    BlockingQueue<int> q(8);  // tiny capacity: producers really block (back-pressure)
    std::atomic<long> sum{0}, received{0};

    std::vector<std::thread> consumers, producers;
    for (int c = 0; c < kConsumers; ++c)
        consumers.emplace_back([&] {
            int v;
            while (q.pop(v)) {  // returns false only after close() and drain
                sum.fetch_add(v, std::memory_order_relaxed);
                received.fetch_add(1, std::memory_order_relaxed);
            }
        });
    for (int p = 0; p < kProducers; ++p)
        producers.emplace_back([&] {
            for (int i = 1; i <= kItems; ++i) q.push(i);
        });

    for (auto& t : producers) t.join();
    q.close();  // all producers are done: let consumers drain and exit
    for (auto& t : consumers) t.join();

    const long expected = static_cast<long>(kProducers) * kItems * (kItems + 1) / 2;
    std::printf("  received=%ld sum=%ld (expected %ld)\n", received.load(), sum.load(), expected);
    CHECK(received == kProducers * kItems && sum == expected);

    int dummy = 0;
    BlockingQueue<int> empty_q(1);
    Stopwatch sw;
    const bool got = empty_q.pop_for(dummy, 50ms);  // timeout instead of hanging forever
    std::printf("  pop_for on empty queue: got=%d after %.0f ms\n", got, sw.ms());
    CHECK(!got);
    empty_q.close();
    CHECK(!empty_q.push(1));
}

// ------------------------------------------------ 2. thread pool
/*
 * Fixed pool of 4 workers (task queue capacity 16, so submit blocks when full) runs 200 CPU
 * tasks; wait_idle() waits for completion. The per-worker counts show how work was spread
 * (varies per run, the total must be 200). Leaving the scope drains and joins the workers,
 * so no detached threads remain.
 */
static void demo_thread_pool() {
    std::puts("== 2. Fixed thread pool ==");
    constexpr unsigned kWorkers = 4;
    constexpr int kTasks = 200;
    std::atomic<long> total{0};
    std::atomic<int> per_worker[kWorkers] = {};
    {
        ThreadPool pool(kWorkers, 16);
        for (int i = 1; i <= kTasks; ++i)
            pool.submit([i, &total, &per_worker] {
                long s = 0;
                for (int k = 0; k < 1000; ++k) s += (i * k) % 7;  // some work
                total.fetch_add(s, std::memory_order_relaxed);
                per_worker[ThreadPool::current_worker()].fetch_add(1, std::memory_order_relaxed);
            });
        pool.wait_idle();
        CHECK(pool.submit([] {}));  // still accepting before shutdown
        pool.wait_idle();
    }  // destructor drains and joins: no detached threads left
    long expected = 0;
    for (int i = 1; i <= kTasks; ++i)
        for (int k = 0; k < 1000; ++k) expected += (i * k) % 7;
    int ran = 0;
    for (auto& c : per_worker) ran += c.load();
    std::printf("  tasks per worker: %d %d %d %d\n", per_worker[0].load(), per_worker[1].load(),
                per_worker[2].load(), per_worker[3].load());
    CHECK(total == expected && ran == kTasks);
}

// ------------------------------------------------ 3. race vs mutex vs atomic
// Runs body on n threads released at the same moment; returns elapsed ms.
template <class Body>
static double run_threads(unsigned n, Body body) {
    /* spin on 'go' so all threads start the timed work together (acquire pairs with release) */
    std::atomic<bool> go{false};
    std::vector<std::thread> ts;
    for (unsigned i = 0; i < n; ++i)
        ts.emplace_back([&] {
            while (!go.load(std::memory_order_acquire)) std::this_thread::yield();
            body();
        });
    Stopwatch sw;
    go.store(true, std::memory_order_release);
    for (auto& t : ts) t.join();
    return sw.ms();
}

/*
 * 4 threads each increment a shared counter 1,000,000 times in four ways: plain volatile (data
 * race, UB, loses updates), std::mutex, std::atomic fetch_add, and a thread-local sum merged
 * once. The three correct variants must reach 4,000,000; compare their ms (a contended mutex
 * is usually the slowest, local+merge the fastest). volatile is not a substitute for atomic.
 */
static void demo_counter_race() {
    std::puts("== 3. Shared counter: race vs mutex vs atomic ==");
    constexpr unsigned kThreads = 4;
    constexpr long kIters = 1000000;
    constexpr long kExpected = static_cast<long>(kThreads) * kIters;

    // Intentional data race (undefined behaviour in the C++ model). volatile only stops the compiler
    // from folding the loop; it gives NO atomicity, which is exactly the lesson.
    volatile long racy = 0;
    const double t_race = run_threads(kThreads, [&] {
        for (long i = 0; i < kIters; ++i) racy = racy + 1;
    });
    const long racy_final = racy;

    long guarded = 0;
    std::mutex m;
    const double t_mutex = run_threads(kThreads, [&] {
        for (long i = 0; i < kIters; ++i) {
            std::lock_guard<std::mutex> lk(m);
            ++guarded;
        }
    });

    std::atomic<long> atom{0};
    const double t_atomic = run_threads(kThreads, [&] {
        for (long i = 0; i < kIters; ++i) atom.fetch_add(1, std::memory_order_relaxed);
    });

    std::atomic<long> merged{0};
    const double t_local = run_threads(kThreads, [&] {
        long local = 0;  // no sharing in the hot loop, one atomic add at the end
        for (long i = 0; i < kIters; ++i) ++local;
        merged.fetch_add(local, std::memory_order_relaxed);
    });

    std::printf("  %-18s %10s %12s %10s\n", "variant", "result", "lost", "ms");
    std::printf("  %-18s %10ld %12ld %10.2f\n", "plain (race)", racy_final, kExpected - racy_final, t_race);
    std::printf("  %-18s %10ld %12ld %10.2f\n", "std::mutex", guarded, kExpected - guarded, t_mutex);
    std::printf("  %-18s %10ld %12ld %10.2f\n", "std::atomic", atom.load(), kExpected - atom.load(), t_atomic);
    std::printf("  %-18s %10ld %12ld %10.2f\n", "local + merge", merged.load(), kExpected - merged.load(), t_local);
    CHECK(guarded == kExpected && atom == kExpected && merged == kExpected);
    std::puts("  (the racy result is usually < expected, but a lucky run can match: absence of a failure proves nothing)");
}

// ------------------------------------------------ 4. deadlock: detect with timeout, fix with scoped_lock
/*
 * Part 1: T1 locks A then B, T2 locks B then A. After 100 ms each holds its first mutex, so the
 * second try_lock_for(300 ms) times out on both: a lock-order-inversion deadlock turned into a
 * detectable error (gave_up must be 2). Part 2: the same two mutexes taken with std::scoped_lock
 * in opposite orders never deadlock; shared must reach 2 x 2000 = 4000.
 */
static void demo_deadlock() {
    std::puts("== 4. Deadlock: lock-order inversion ==");
    std::timed_mutex a, b;
    std::atomic<int> gave_up{0};

    auto worker = [&](std::timed_mutex& first, std::timed_mutex& second, const char* name) {
        std::unique_lock<std::timed_mutex> l1(first);
        std::this_thread::sleep_for(100ms);  // both threads now hold their first mutex
        if (second.try_lock_for(300ms)) {    // a plain lock() here would hang forever
            second.unlock();
            return;
        }
        std::printf("  %s: timed out waiting for the second mutex -> deadlock detected\n", name);
        gave_up.fetch_add(1);
        // Keep holding 'first' until the peer has also given up (bounded), otherwise the peer could succeed.
        Stopwatch sw;
        while (gave_up.load() < 2 && sw.ms() < 2000.0) std::this_thread::yield();
    };
    std::thread t1(worker, std::ref(a), std::ref(b), "T1 (A then B)");
    std::thread t2(worker, std::ref(b), std::ref(a), "T2 (B then A)");
    t1.join();
    t2.join();
    CHECK(gave_up == 2);

    long shared = 0;
    auto fixed = [&](std::timed_mutex& x, std::timed_mutex& y) {
        for (int i = 0; i < 2000; ++i) {
            std::scoped_lock lk(x, y);  // locks both with a deadlock-avoidance algorithm, any order
            ++shared;
            std::this_thread::yield();
        }
    };
    std::thread f1(fixed, std::ref(a), std::ref(b));
    std::thread f2(fixed, std::ref(b), std::ref(a));  // opposite order, still safe
    f1.join();
    f2.join();
    std::printf("  scoped_lock fix: shared=%ld (expected 4000)\n", shared);
    CHECK(shared == 4000);
}

// ------------------------------------------------ 5. memory_order release/acquire
/*
 * Ping-pong over 20000 rounds: the writer stores plain 'payload' then release-stores 'ready';
 * the reader acquire-loads 'ready' and must see the matching payload (stale reads must be 0).
 * Release/acquire is what makes the plain write visible; the reader acks so the writer does
 * not overwrite early. Relaxed would be enough only for a pure statistics counter.
 */
static void demo_memory_order() {
    std::puts("== 5. atomic release/acquire publication ==");
    constexpr int kRounds = 20000;
    int payload = 0;  // plain data, published via the atomics below
    std::atomic<int> ready{0}, ack{0};
    int bad = 0;

    std::thread consumer([&] {
        for (int r = 1; r <= kRounds; ++r) {
            while (ready.load(std::memory_order_acquire) != r) std::this_thread::yield();
            // acquire pairs with the release store: the write to payload is guaranteed visible
            if (payload != r * 3) ++bad;
            ack.store(r, std::memory_order_release);
        }
    });
    for (int r = 1; r <= kRounds; ++r) {
        payload = r * 3;                              // 1) write data
        ready.store(r, std::memory_order_release);    // 2) publish: earlier writes cannot move after this
        while (ack.load(std::memory_order_acquire) != r) std::this_thread::yield();
    }
    consumer.join();
    std::printf("  %d rounds, stale reads: %d\n", kRounds, bad);
    CHECK(bad == 0);
    std::puts("  (relaxed would be enough for a pure statistics counter, but NOT for publishing data)");
}

/* Prints the hardware thread count, runs the five demos and returns 0 only if all CHECKs passed. */
int main() {
    std::printf("hardware threads: %u\n", std::thread::hardware_concurrency());
    Stopwatch total;
    demo_producer_consumer();
    demo_thread_pool();
    demo_counter_race();
    demo_deadlock();
    demo_memory_order();
    std::printf("\n%s (%d failed checks, %.0f ms total)\n", g_failures == 0 ? "ALL OK" : "FAILURES",
                g_failures, total.ms());
    return g_failures == 0 ? 0 : 1;
}
