#pragma once
#include <cstdint>
#include <memory>
#include <utility>

namespace lab08 {

// ---- Simulated GPIO bank: one bit per pin in an output data register. ----
inline std::uint32_t g_gpio_odr = 0;      // pin levels
inline std::uint32_t g_gpio_claimed = 0;  // pins owned by a GpioPin object

// RAII owner of one pin: claims on construction, drives low and releases on destruction.
// Move-only, so exactly one object owns a pin at any time.
class GpioPin {
public:
    explicit GpioPin(unsigned pin, bool initial_high = false) : pin_(-1) {
        if (pin >= 32u || (g_gpio_claimed & mask(pin)) != 0u) return;  // invalid or already owned
        pin_ = static_cast<int>(pin);
        g_gpio_claimed |= mask(pin);
        write(initial_high);
    }
    ~GpioPin() { release(); }

    GpioPin(const GpioPin&) = delete;
    GpioPin& operator=(const GpioPin&) = delete;
    GpioPin(GpioPin&& o) noexcept : pin_(std::exchange(o.pin_, -1)) {}
    GpioPin& operator=(GpioPin&& o) noexcept {
        if (this != &o) {
            release();
            pin_ = std::exchange(o.pin_, -1);
        }
        return *this;
    }

    bool valid() const { return pin_ >= 0; }
    void write(bool high) {
        if (!valid()) return;
        const std::uint32_t m = mask(static_cast<unsigned>(pin_));
        if (high) g_gpio_odr |= m; else g_gpio_odr &= ~m;
    }
    bool read() const { return valid() && (g_gpio_odr & mask(static_cast<unsigned>(pin_))) != 0u; }

private:
    static std::uint32_t mask(unsigned pin) { return 1u << pin; }
    void release() {
        if (!valid()) return;
        write(false);
        g_gpio_claimed &= ~mask(static_cast<unsigned>(pin_));
        pin_ = -1;
    }
    int pin_;
};

// ---- Scoped lock over anything with lock()/unlock() (C++17 class template argument deduction). ----
template <class Lockable>
class ScopedLock {
public:
    explicit ScopedLock(Lockable& l) : l_(l) { l_.lock(); }
    ~ScopedLock() { l_.unlock(); }
    ScopedLock(const ScopedLock&) = delete;
    ScopedLock& operator=(const ScopedLock&) = delete;

private:
    Lockable& l_;
};

// Simulated "disable interrupts" critical section; the depth counter makes nesting safe.
struct SimIrqMask {
    unsigned depth = 0;
    void lock() { ++depth; }
    void unlock() { --depth; }
    bool irqs_enabled() const { return depth == 0; }
};

// ---- C-style handle API (fake open/close of a file descriptor), backed by a static pool: no heap. ----
struct FakeFile {
    int fd;
    bool in_use;
};
inline FakeFile g_file_pool[4] = {{3, false}, {4, false}, {5, false}, {6, false}};
inline int g_open_calls = 0;
inline int g_close_calls = 0;

inline FakeFile* fake_open(const char* /*path*/) {
    for (FakeFile& f : g_file_pool) {
        if (!f.in_use) {
            f.in_use = true;
            ++g_open_calls;
            return &f;
        }
    }
    return nullptr;  // like open() returning -1 / EMFILE
}
inline int fake_close(FakeFile* f) {
    if (f == nullptr || !f->in_use) return -1;  // double close detected
    f->in_use = false;
    ++g_close_calls;
    return 0;
}
inline int open_files() {
    int n = 0;
    for (const FakeFile& f : g_file_pool) n += f.in_use ? 1 : 0;
    return n;
}

// Stateless deleter: unique_ptr stays pointer-sized (no space overhead).
struct FileCloser {
    void operator()(FakeFile* f) const noexcept { fake_close(f); }
};
using UniqueFile = std::unique_ptr<FakeFile, FileCloser>;

}  // namespace lab08
