/*
 * Lab 10: measure, don't guess. Each demo compares variants that compute the SAME result.
 *
 * PURPOSE: performance on real hardware is dominated by memory access patterns more than by
 * instruction counts. The lab shows cache-line effects (row vs column, linear vs strided,
 * AoS vs SoA), branch prediction, memcpy vs a hand loop, call overhead (inline / other TU /
 * function pointer) and lookup table vs compute. Interview point: benchmark the optimized build
 * you ship, check results are identical, and stop the optimizer deleting the work.
 *
 * DEMOS: seven groups, each timed with bench() (1 warm-up + 5 runs, min and median). All variants
 * of a group must return the same checksum, otherwise the program reports a failure.
 *
 * RUN / DEBUG: target lab10_performance_cache, exe
 *   build\debug\labs\lab10-performance-cache\lab10_performance_cache.exe
 * Run it from the repo root D:\EmbeddedCCPlusPractise (about 3 s in debug). Compare with the
 * release preset (-O2): inspect the assembly to see why some gaps vanish.
 *
 * EXPECTED OUTPUT: a "Build: ..." line, then a table of group / variant / min ms / median ms /
 * speedup (vs the first row of the group; <1 means slower) and "ALL OK" with exit code 0.
 * Cache-bound groups stay slow at any -O level; branch, copy and call gaps depend on -O.
 */
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <utility>
#include <vector>

#include "bench.hpp"
#include "kernels.h"

using namespace lab10;

/* All benchmark rows in run order (printed by print_table) and the failed-group counter. */
static std::vector<Result> g_rows;
static int g_failures = 0;

/*
 * Call after each group: compares every row's checksum with the group's first row (rows from
 * first_row to the end). A mismatch bumps g_failures (a fast wrong answer is worthless).
 */
static void finish_group(std::size_t first_row) {
    bool same = true;
    for (std::size_t i = first_row + 1; i < g_rows.size(); ++i) same = same && g_rows[i].value == g_rows[first_row].value;
    if (!same) {
        ++g_failures;
        std::printf("  [FAIL] results differ in group %s\n", g_rows[first_row].group.c_str());
    }
}

/* Tiny xorshift32 PRNG (deterministic seed) used to fill the test data; updates s in place. */
static std::uint32_t xorshift32(std::uint32_t& s) {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
}

/* Stores one benchmark result (moved) in the global table. */
static void add(Result r) { g_rows.push_back(std::move(r)); }

/*
 * 1. Cache lines: C arrays are row-major, so walking down a column jumps a whole row each step.
 * Sums the same 4096x4096 uint32 matrix by rows and by columns; the column walk touches a new
 * cache line on every access and is much slower at any -O level.
 */
static void demo_2d() {
    constexpr std::size_t N = 4096;  // 64 MB of uint32: far larger than any cache
    std::vector<std::uint32_t> m(N * N);
    std::uint32_t s = 1;
    for (auto& v : m) v = xorshift32(s) & 0xFFu;
    const std::uint32_t* p = m.data();
    const std::size_t first = g_rows.size();
    add(bench("2D 4096x4096", "row-major (stride 1)", [&] {
        std::uint64_t sum = 0;
        for (std::size_t r = 0; r < N; ++r)
            for (std::size_t c = 0; c < N; ++c) sum += p[r * N + c];
        return sum;
    }));
    add(bench("2D 4096x4096", "column-major (stride 16K)", [&] {
        std::uint64_t sum = 0;
        for (std::size_t c = 0; c < N; ++c)
            for (std::size_t r = 0; r < N; ++r) sum += p[r * N + c];
        return sum;
    }));
    finish_group(first);
}

/* 2. Data layout: summing one field of an AoS drags the other 7 fields through the cache. */
struct ParticleAoS {
    std::uint32_t x, y, z, vx, vy, vz, mass, life;  // 32 bytes: 2 particles per cache line
};

/*
 * Sums only the x field of 1M particles, 8 passes: array-of-structs (32 B stride, half of each
 * cache line is wasted) vs struct-of-arrays (x values contiguous). SoA moves less memory and is
 * easier to vectorise; AoS wins when whole objects are accessed together.
 */
static void demo_aos_soa() {
    constexpr std::size_t N = 1u << 20;
    std::vector<ParticleAoS> aos(N);
    std::vector<std::uint32_t> soa_x(N);
    std::uint32_t s = 7;
    for (std::size_t i = 0; i < N; ++i) {
        aos[i] = ParticleAoS{xorshift32(s) & 0xFFu, 1, 2, 3, 4, 5, 6, 7};
        soa_x[i] = aos[i].x;
    }
    const std::size_t first = g_rows.size();
    add(bench("sum one field", "AoS (32 B stride)", [&] {
        std::uint64_t sum = 0;
        for (int pass = 0; pass < 8; ++pass)
            for (std::size_t i = 0; i < N; ++i) sum += aos[i].x;
        return sum;
    }));
    add(bench("sum one field", "SoA (contiguous)", [&] {
        std::uint64_t sum = 0;
        for (int pass = 0; pass < 8; ++pass)
            for (std::size_t i = 0; i < N; ++i) sum += soa_x[i];
        return sum;
    }));
    finish_group(first);
}

/*
 * 3. Same number of loads; strided ones touch a new cache line each time (64 B = 16 ints).
 * 1M loads x 16 passes from a 64 MB array, stride 1 vs stride 16: identical instruction count,
 * the strided version is bound by memory/cache-line traffic.
 */
static void demo_stride() {
    constexpr std::size_t kSize = 1u << 24;  // 64 MB
    constexpr std::size_t kAccesses = 1u << 20;
    constexpr std::size_t kStride = 16;
    std::vector<std::uint32_t> a(kSize, 1u);
    const std::uint32_t* p = a.data();
    const std::size_t first = g_rows.size();
    add(bench("linear vs stride", "linear (stride 1)", [&] {
        std::uint64_t sum = 0;
        for (int pass = 0; pass < 16; ++pass)
            for (std::size_t i = 0; i < kAccesses; ++i) sum += p[i];
        return sum;
    }));
    add(bench("linear vs stride", "strided (stride 16)", [&] {
        std::uint64_t sum = 0;
        for (int pass = 0; pass < 16; ++pass)
            for (std::size_t i = 0; i < kAccesses; ++i) sum += p[i * kStride];
        return sum;
    }));
    finish_group(first);
}

/*
 * 4. Branch prediction: identical work, but sorted data makes the branch predictable.
 * At -O2 the compiler may turn the branch into cmov/SIMD and erase the difference: check the assembly.
 * Sums bytes >= 128 over random vs sorted copies of the same data (same checksum).
 */
static void demo_branch() {
    constexpr std::size_t N = 1u << 20;
    std::vector<std::uint8_t> unsorted(N);
    std::uint32_t s = 99;
    for (auto& v : unsorted) v = static_cast<std::uint8_t>(xorshift32(s) >> 24);
    std::vector<std::uint8_t> sorted = unsorted;
    std::sort(sorted.begin(), sorted.end());
    auto kernel = [](const std::vector<std::uint8_t>& d) {
        std::uint64_t sum = 0;
        for (int pass = 0; pass < 10; ++pass)
            for (std::uint8_t v : d)
                if (v >= 128) sum += v;
        return sum;
    };
    const std::size_t first = g_rows.size();
    add(bench("branch sum", "unsorted (random)", [&] { return kernel(unsorted); }));
    add(bench("branch sum", "sorted (predictable)", [&] { return kernel(sorted); }));
    finish_group(first);
}

/*
 * 5. Library vs hand-written copy. At -O2 GCC may recognise the loop and emit memcpy itself.
 * Copies 4 MB eight times with a byte loop vs memcpy; clobber() keeps each pass from being
 * merged or removed. The checksum is three sampled bytes of the destination.
 */
static void demo_copy() {
    constexpr std::size_t N = 4u << 20;  // 4 MB
    std::vector<std::uint8_t> src(N), dst(N, 0);
    std::uint32_t s = 5;
    for (auto& v : src) v = static_cast<std::uint8_t>(xorshift32(s));
    const std::uint8_t* ps = src.data();
    std::uint8_t* pd = dst.data();
    auto digest = [&] { return static_cast<std::uint64_t>(pd[0]) + pd[N / 2] + pd[N - 1]; };
    const std::size_t first = g_rows.size();
    add(bench("copy 4 MB x8", "byte loop", [&] {
        for (int pass = 0; pass < 8; ++pass) {
            for (std::size_t i = 0; i < N; ++i) pd[i] = ps[i];
            clobber();  // each pass must really happen
        }
        return digest();
    }));
    add(bench("copy 4 MB x8", "memcpy", [&] {
        for (int pass = 0; pass < 8; ++pass) {
            std::memcpy(pd, ps, N);
            clobber();
        }
        return digest();
    }));
    finish_group(first);
}

/*
 * 6. Call overhead: inlined vs cross-TU call vs indirect call. At -O0 nothing is inlined, so the
 * gap mostly vanishes.
 * mix_inline is the inlinable version of the kernel; mix_extern lives in kernels.c (another TU).
 */
static inline std::uint32_t mix_inline(std::uint32_t acc, std::uint32_t v) { return acc * 31u + v; }

/*
 * Runs the same 40M-iteration mixing loop through an inlined call, a direct call into another
 * translation unit, and a volatile function pointer the optimizer cannot see through.
 */
static void demo_calls() {
    constexpr std::uint32_t N = 40u * 1000u * 1000u;
    std::uint32_t (*volatile fp)(std::uint32_t, std::uint32_t) = mix_extern;  // volatile: target unknown to the optimizer
    const std::size_t first = g_rows.size();
    add(bench("call overhead", "inline direct", [&] {
        std::uint32_t acc = 1;
        for (std::uint32_t i = 0; i < N; ++i) acc = mix_inline(acc, i);
        return static_cast<std::uint64_t>(acc);
    }));
    add(bench("call overhead", "direct call (other TU)", [&] {
        std::uint32_t acc = 1;
        for (std::uint32_t i = 0; i < N; ++i) acc = mix_extern(acc, i);
        return static_cast<std::uint64_t>(acc);
    }));
    add(bench("call overhead", "function pointer", [&] {
        auto f = fp;
        std::uint32_t acc = 1;
        for (std::uint32_t i = 0; i < N; ++i) acc = f(acc, i);
        return static_cast<std::uint64_t>(acc);
    }));
    finish_group(first);
}

/*
 * 7. Lookup vs compute: a 256-byte table lives in L1; a 64 KB table could evict the data you care about.
 * Builds the popcount table at compile time (constexpr, so it can live in flash on an MCU).
 */
static constexpr std::array<std::uint8_t, 256> make_popcount_table() {
    std::array<std::uint8_t, 256> t{};
    for (std::size_t i = 0; i < 256; ++i) {
        std::uint8_t c = 0;
        for (std::size_t b = 0; b < 8; ++b) c = static_cast<std::uint8_t>(c + ((i >> b) & 1u));
        t[i] = c;
    }
    return t;
}
static constexpr std::array<std::uint8_t, 256> kPopTable = make_popcount_table();

/*
 * Counts set bits in 1M random bytes (8 passes) three ways: bit-shift loop, the 256-entry
 * table, and __builtin_popcount (a library call unless built with -mpopcnt). All three
 * must agree; the table is usually the clear winner over the loop.
 */
static void demo_table() {
    constexpr std::size_t N = 1u << 20;
    std::vector<std::uint8_t> data(N);
    std::uint32_t s = 3;
    for (auto& v : data) v = static_cast<std::uint8_t>(xorshift32(s) >> 16);
    const std::size_t first = g_rows.size();
    add(bench("popcount bytes", "compute (bit loop)", [&] {
        std::uint64_t sum = 0;
        for (int pass = 0; pass < 8; ++pass)
            for (std::uint8_t v : data) {
                unsigned c = 0;
                for (unsigned x = v; x != 0; x >>= 1) c += x & 1u;
                sum += c;
            }
        return sum;
    }));
    add(bench("popcount bytes", "256-entry table", [&] {
        std::uint64_t sum = 0;
        for (int pass = 0; pass < 8; ++pass)
            for (std::uint8_t v : data) sum += kPopTable[v];
        return sum;
    }));
    add(bench("popcount bytes", "__builtin_popcount", [&] {
        std::uint64_t sum = 0;
        for (int pass = 0; pass < 8; ++pass)
            for (std::uint8_t v : data) sum += static_cast<unsigned>(__builtin_popcount(v));
        return sum;
    }));
    finish_group(first);
}

/* Reports the build type (-O0 vs optimized), runs the seven groups, prints the table, exits 0 if
 * all groups produced identical results. */
int main() {
#ifdef __OPTIMIZE__
    std::puts("Build: optimized (-O1 or higher)");
#else
    std::puts("Build: NOT optimized (-O0). Compare with the release preset!");
#endif
    std::puts("Benchmarking (1 warmup + 5 timed runs each, min and median reported)...");
    demo_2d();
    demo_aos_soa();
    demo_stride();
    demo_branch();
    demo_copy();
    demo_calls();
    demo_table();
    print_table(g_rows);
    std::puts("\nspeedup = baseline(first row of group) min time / this variant's min time; <1 means slower.");
    std::puts(g_failures == 0 ? "ALL OK (all variants of each group produced identical results)" : "FAILURES");
    return g_failures == 0 ? 0 : 1;
}
