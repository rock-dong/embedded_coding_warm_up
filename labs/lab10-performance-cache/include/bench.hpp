#pragma once
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace lab10 {

// Compiler barrier: the compiler must assume memory was read and written here, so it cannot delete or hoist the work.
inline void clobber() {
#if defined(__GNUC__)
    __asm__ __volatile__("" : : : "memory");
#endif
}

// Forces a value to be "used" (kept in a register/memory) without generating real code.
template <class T>
inline void do_not_optimize(const T& v) {
#if defined(__GNUC__)
    __asm__ __volatile__("" : : "g"(v) : "memory");
#else
    (void)v;
#endif
}

inline volatile std::uint64_t g_sink = 0;  // last-resort sink: a volatile store can never be removed

struct Result {
    std::string group, name;
    double min_ms = 0.0, median_ms = 0.0;
    std::uint64_t value = 0;  // checksum from the first timed run: variants of one group must agree
};

// Warm up (caches, page faults, frequency scaling), then time `repeat` runs.
// min = best case with least noise, median = typical; a big gap between them means a noisy machine.
template <class F>
Result bench(const char* group, const char* name, F&& f, int warmup = 1, int repeat = 5) {
    using clock = std::chrono::steady_clock;
    Result r;
    r.group = group;
    r.name = name;
    for (int i = 0; i < warmup; ++i) {
        const std::uint64_t v = f();
        do_not_optimize(v);
        g_sink = v;
    }
    std::vector<double> t;
    for (int i = 0; i < repeat; ++i) {
        clobber();
        const auto t0 = clock::now();
        const std::uint64_t v = f();
        clobber();
        const auto t1 = clock::now();
        do_not_optimize(v);
        g_sink = v;
        if (i == 0) r.value = v;
        t.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
    }
    std::sort(t.begin(), t.end());
    r.min_ms = t.front();
    r.median_ms = t[t.size() / 2];
    return r;
}

inline void print_table(const std::vector<Result>& rows) {
    std::printf("\n%-16s %-26s %10s %10s %9s\n", "group", "variant", "min ms", "median ms", "speedup");
    std::printf("%-16s %-26s %10s %10s %9s\n", "----------------", "--------------------------", "----------",
                "----------", "---------");
    const Result* base = nullptr;  // first row of each group is the baseline
    for (const Result& r : rows) {
        if (base == nullptr || base->group != r.group) base = &r;
        const double speedup = r.min_ms > 0.0 ? base->min_ms / r.min_ms : 0.0;
        std::printf("%-16s %-26s %10.3f %10.3f %8.2fx\n", r.group.c_str(), r.name.c_str(), r.min_ms,
                    r.median_ms, speedup);
    }
}

}  // namespace lab10
