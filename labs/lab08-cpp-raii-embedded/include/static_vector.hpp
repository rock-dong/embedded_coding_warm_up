#pragma once
#include <array>
#include <cstddef>
#include <new>
#include <type_traits>
#include <utility>

namespace lab08 {

// Fixed-capacity vector: storage is part of the object (stack/.bss), so it never touches the heap.
// Failure is reported by return value (no exceptions). Requires default-constructible T for simplicity.
template <class T, std::size_t N>
class StaticVector {
    static_assert(N > 0, "capacity must be > 0");
    static_assert(std::is_default_constructible_v<T>, "T must be default constructible");

public:
    constexpr bool push_back(const T& v) {
        if (full()) return false;
        data_[size_++] = v;
        return true;
    }
    constexpr bool pop_back() {
        if (empty()) return false;
        --size_;
        return true;
    }
    constexpr void clear() { size_ = 0; }
    constexpr T* get(std::size_t i) { return i < size_ ? &data_[i] : nullptr; }  // bounds-checked access
    constexpr T& operator[](std::size_t i) { return data_[i]; }                   // unchecked, like std::vector
    constexpr const T& operator[](std::size_t i) const { return data_[i]; }
    constexpr std::size_t size() const { return size_; }
    static constexpr std::size_t capacity() { return N; }
    constexpr bool empty() const { return size_ == 0; }
    constexpr bool full() const { return size_ == N; }
    constexpr T* begin() { return data_.data(); }
    constexpr T* end() { return data_.data() + size_; }
    constexpr const T* begin() const { return data_.data(); }
    constexpr const T* end() const { return data_.data() + size_; }

private:
    std::array<T, N> data_{};
    std::size_t size_ = 0;
};

// Usable in constant expressions, so capacity behaviour is verified by the compiler.
constexpr std::size_t count_accepted_pushes() {
    StaticVector<int, 4> v;
    std::size_t ok = 0;
    for (int i = 0; i < 6; ++i) ok += v.push_back(i) ? 1u : 0u;
    return ok;
}
static_assert(count_accepted_pushes() == 4, "5th and 6th push must be rejected");
static_assert(sizeof(StaticVector<char, 8>) >= 8, "storage lives inside the object");

// Holds one T in static/stack storage; lifetime is controlled explicitly (placement new + manual dtor).
template <class T>
class InPlace {
public:
    InPlace() = default;
    InPlace(const InPlace&) = delete;
    InPlace& operator=(const InPlace&) = delete;
    ~InPlace() { reset(); }

    template <class... Args>
    T* emplace(Args&&... args) {
        reset();
        obj_ = ::new (static_cast<void*>(storage_)) T(std::forward<Args>(args)...);
        return obj_;
    }
    void reset() noexcept {
        if (obj_ != nullptr) {
            obj_->~T();  // explicit destructor call: operator delete must NOT be used here
            obj_ = nullptr;
        }
    }
    T* get() noexcept { return obj_; }
    const void* storage_address() const { return storage_; }

private:
    alignas(T) unsigned char storage_[sizeof(T)];
    T* obj_ = nullptr;
};

}  // namespace lab08
