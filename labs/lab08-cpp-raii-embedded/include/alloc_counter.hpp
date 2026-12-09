#pragma once
#include <cstddef>

namespace lab08::alloc {

// Totals since program start, maintained by the global operator new/delete override in alloc_counter.cpp.
std::size_t allocations() noexcept;
std::size_t deallocations() noexcept;
std::size_t bytes() noexcept;

// Snapshot helper: "how many heap allocations happened since I was constructed?"
class AllocProbe {
public:
    AllocProbe() noexcept : a0_(allocations()), b0_(bytes()) {}
    std::size_t allocs() const noexcept { return allocations() - a0_; }
    std::size_t bytes_allocated() const noexcept { return bytes() - b0_; }

private:
    std::size_t a0_, b0_;
};

}  // namespace lab08::alloc
