#include "alloc_counter.hpp"

#include <atomic>
#include <cstdlib>
#include <new>

namespace {
std::atomic<std::size_t> g_allocs{0};
std::atomic<std::size_t> g_frees{0};
std::atomic<std::size_t> g_bytes{0};

void* counted_malloc(std::size_t n) noexcept {
    void* p = std::malloc(n != 0 ? n : 1);  // new must return a unique non-null pointer even for size 0
    if (p != nullptr) {
        g_allocs.fetch_add(1, std::memory_order_relaxed);
        g_bytes.fetch_add(n, std::memory_order_relaxed);
    }
    return p;
}
void counted_free(void* p) noexcept {
    if (p == nullptr) return;
    g_frees.fetch_add(1, std::memory_order_relaxed);
    std::free(p);
}
// No exceptions on purpose (works with -fno-exceptions): out-of-memory is fatal.
void* counted_new_or_abort(std::size_t n) {
    void* p = counted_malloc(n);
    if (p == nullptr) std::abort();
    return p;
}
}  // namespace

// Replacement allocation functions: every heap allocation in the program is counted.
void* operator new(std::size_t n) { return counted_new_or_abort(n); }
void* operator new[](std::size_t n) { return counted_new_or_abort(n); }
void* operator new(std::size_t n, const std::nothrow_t&) noexcept { return counted_malloc(n); }
void* operator new[](std::size_t n, const std::nothrow_t&) noexcept { return counted_malloc(n); }
void operator delete(void* p) noexcept { counted_free(p); }
void operator delete[](void* p) noexcept { counted_free(p); }
void operator delete(void* p, std::size_t) noexcept { counted_free(p); }
void operator delete[](void* p, std::size_t) noexcept { counted_free(p); }

namespace lab08::alloc {
std::size_t allocations() noexcept { return g_allocs.load(std::memory_order_relaxed); }
std::size_t deallocations() noexcept { return g_frees.load(std::memory_order_relaxed); }
std::size_t bytes() noexcept { return g_bytes.load(std::memory_order_relaxed); }
}  // namespace lab08::alloc
