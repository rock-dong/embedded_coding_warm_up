#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <utility>

namespace lab08 {

struct OpCounters {
    unsigned ctor = 0, copy = 0, move = 0, dtor = 0;
    void reset() { *this = OpCounters{}; }
};

// Rule of 3: owns raw memory, has copy ctor/assign/dtor but NO move operations.
// std::move(x) therefore silently falls back to a deep copy (and a new[]).
class LegacyBuffer {
public:
    static inline OpCounters stats;

    explicit LegacyBuffer(std::size_t n) : size_(n), data_(new std::uint8_t[n]()) { ++stats.ctor; }
    LegacyBuffer(const LegacyBuffer& o) : size_(o.size_), data_(new std::uint8_t[o.size_]) {
        std::memcpy(data_, o.data_, size_);
        ++stats.copy;
    }
    LegacyBuffer& operator=(const LegacyBuffer& o) {
        if (this != &o) {
            auto* p = new std::uint8_t[o.size_];  // allocate first: stays valid if it fails
            std::memcpy(p, o.data_, o.size_);
            delete[] data_;
            data_ = p;
            size_ = o.size_;
        }
        ++stats.copy;
        return *this;
    }
    ~LegacyBuffer() {
        delete[] data_;
        ++stats.dtor;
    }
    std::size_t size() const { return size_; }

private:
    std::size_t size_;
    std::uint8_t* data_;
};

// Rule of 5, move-only: copying is deleted, moves steal the pointer and are noexcept
// (std::vector only uses move on reallocation if it cannot throw).
class MoveBuffer {
public:
    static inline OpCounters stats;

    explicit MoveBuffer(std::size_t n) : size_(n), data_(new std::uint8_t[n]()) { ++stats.ctor; }
    MoveBuffer(const MoveBuffer&) = delete;
    MoveBuffer& operator=(const MoveBuffer&) = delete;
    MoveBuffer(MoveBuffer&& o) noexcept
        : size_(std::exchange(o.size_, 0)), data_(std::exchange(o.data_, nullptr)) {
        ++stats.move;
    }
    MoveBuffer& operator=(MoveBuffer&& o) noexcept {
        if (this != &o) {
            delete[] data_;
            size_ = std::exchange(o.size_, 0);
            data_ = std::exchange(o.data_, nullptr);
        }
        ++stats.move;
        return *this;
    }
    ~MoveBuffer() {
        delete[] data_;  // delete[] nullptr is a no-op, so moved-from objects are safe
        ++stats.dtor;
    }
    std::size_t size() const { return size_; }
    bool empty() const { return data_ == nullptr; }

private:
    std::size_t size_;
    std::uint8_t* data_;
};

// Rule of 0: members manage themselves, so no special member is written at all.
// It is implicitly move-only because MoveBuffer is.
struct Frame {
    std::uint16_t id;
    MoveBuffer payload;
};

// Plain data: trivially copyable (memcpy/DMA friendly) and rule of 0.
struct Packet {
    std::array<std::uint8_t, 16> bytes{};
    std::uint16_t id = 0;
};

}  // namespace lab08
