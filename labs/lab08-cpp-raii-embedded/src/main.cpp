// Lab 08: embedded-style C++ (RAII, rule of 0/3/5, constexpr, no-heap containers).
// Deliberately no throw/try/dynamic_cast/typeid so it also builds with -fno-exceptions -fno-rtti.
#include <cstdint>
#include <cstdio>
#include <type_traits>
#include <vector>

#include "alloc_counter.hpp"
#include "buffers.hpp"
#include "crc.hpp"
#include "raii.hpp"
#include "static_vector.hpp"

using namespace lab08;

static int g_failures = 0;
#define CHECK(cond)                                                      \
    do {                                                                 \
        const bool ok_ = (cond);                                         \
        std::printf("  [%s] %s\n", ok_ ? "PASS" : "FAIL", #cond);        \
        if (!ok_) ++g_failures;                                          \
    } while (0)

// ---------------------------------------------------------------- 1. RAII
static void demo_raii() {
    std::puts("== 1. RAII: GPIO pin and scoped lock ==");
    {
        GpioPin led(5, true);
        GpioPin dup(5);  // same pin again: must be refused, not silently shared
        std::printf("  led valid=%d level=%d, duplicate valid=%d, ODR=0x%08X\n", led.valid(),
                    led.read(), dup.valid(), static_cast<unsigned>(g_gpio_odr));
        CHECK(led.valid() && !dup.valid());

        GpioPin moved(std::move(led));  // ownership transfer; the pin is not driven low
        CHECK(!led.valid() && moved.valid() && moved.read());
    }  // 'moved' destroyed here: pin driven low and released on every exit path
    CHECK(g_gpio_odr == 0u && g_gpio_claimed == 0u);

    SimIrqMask irq;
    {
        ScopedLock outer(irq);
        {
            ScopedLock inner(irq);
            std::printf("  nested critical section depth=%u\n", irq.depth);
        }
        CHECK(!irq.irqs_enabled());
    }
    CHECK(irq.irqs_enabled());
}

// ---------------------------------------------------------------- 2. unique_ptr + custom deleter
static int use_file_early_exit(bool fail) {
    UniqueFile f(fake_open("/dev/ttyS0"));
    if (!f) return -1;
    if (fail) return -2;  // early return: the deleter still closes the handle
    return f->fd;
}

static void demo_unique_ptr() {
    std::puts("== 2. unique_ptr with custom deleter for a C handle ==");
    const int open0 = g_open_calls, close0 = g_close_calls;
    std::printf("  ok path returned fd=%d, error path returned %d\n", use_file_early_exit(false),
                use_file_early_exit(true));
    CHECK(g_open_calls - open0 == 2 && g_close_calls - close0 == 2 && open_files() == 0);

    UniqueFile a(fake_open("a")), b(fake_open("b")), c(fake_open("c")), d(fake_open("d"));
    UniqueFile e(fake_open("e"));  // pool has 4 slots: exhaustion must be handled, not ignored
    CHECK(a && d && !e);
    b.reset();  // explicit early release
    CHECK(open_files() == 3);

    auto fn_deleter = [](FakeFile* p) { fake_close(p); };
    CHECK(sizeof(UniqueFile) == sizeof(void*));
    CHECK(sizeof(std::unique_ptr<FakeFile, decltype(fn_deleter)>) == sizeof(void*));
    CHECK(sizeof(std::unique_ptr<FakeFile, void (*)(FakeFile*)>) > sizeof(void*));
}

// ---------------------------------------------------------------- 3. rule of 0/3/5
static void sink_by_value(MoveBuffer b) { std::printf("  sink got %zu bytes\n", b.size()); }

static void demo_rules() {
    std::puts("== 3. Rule of 3 / 5 / 0 with copy and move counters ==");
    std::printf("  heap allocations are real here: each buffer does new[]\n");
    LegacyBuffer::stats.reset();
    MoveBuffer::stats.reset();

    {
        const alloc::AllocProbe probe;
        LegacyBuffer a(256);
        LegacyBuffer b = a;             // copy ctor
        LegacyBuffer c = std::move(a);  // no move ctor: falls back to a deep copy
        std::printf("  LegacyBuffer: ctor=%u copy=%u move=%u, allocs=%zu\n", LegacyBuffer::stats.ctor,
                    LegacyBuffer::stats.copy, LegacyBuffer::stats.move, probe.allocs());
        CHECK(LegacyBuffer::stats.copy == 2 && c.size() == 256 && b.size() == 256);
    }
    CHECK(LegacyBuffer::stats.dtor == 3);

    {
        const alloc::AllocProbe probe;
        MoveBuffer m(256);
        MoveBuffer n = std::move(m);  // pointer steal, no allocation
        sink_by_value(std::move(n));
        std::printf("  MoveBuffer:   ctor=%u copy=n/a move=%u, allocs=%zu\n", MoveBuffer::stats.ctor,
                    MoveBuffer::stats.move, probe.allocs());
        CHECK(m.empty() && n.empty());  // moved-from objects stay valid but empty
        CHECK(probe.allocs() == 1);
    }

    std::vector<MoveBuffer> v;
    v.reserve(4);  // reserve avoids reallocation moves
    for (int i = 0; i < 4; ++i) v.emplace_back(16);
    Frame f{1, MoveBuffer(8)};  // Frame has no special members (rule of 0)

    static_assert(!std::is_copy_constructible_v<MoveBuffer>);
    static_assert(std::is_nothrow_move_constructible_v<MoveBuffer>);
    static_assert(!std::is_copy_constructible_v<Frame> && std::is_nothrow_move_constructible_v<Frame>);
    static_assert(std::is_trivially_copyable_v<Packet>, "Packet can be memcpy'd / sent by DMA");
    static_assert(!std::is_nothrow_move_constructible_v<LegacyBuffer>, "rule of 3: no move, copy is used");
    CHECK(f.payload.size() == 8 && v.size() == 4);
}

// ---------------------------------------------------------------- 4. constexpr
static void demo_constexpr() {
    std::puts("== 4. constexpr CRC-32 table (checked by static_assert in crc.hpp) ==");
    constexpr std::uint32_t kCheck = crc32("123456789", 9);  // evaluated at compile time
    std::printf("  crc32(\"123456789\") = 0x%08X (computed by the compiler)\n", static_cast<unsigned>(kCheck));
    const std::uint8_t frame[] = {0xDE, 0xAD, 0xBE, 0xEF};
    std::printf("  crc32(DEADBEEF)    = 0x%08X (run time, same table)\n", static_cast<unsigned>(crc32(frame, sizeof frame)));
    CHECK(kCheck == 0xCBF43926u);
}

// ---------------------------------------------------------------- 5. static_vector and placement new
struct Sensor {
    int id;
    explicit Sensor(int i) : id(i) { std::printf("  Sensor(%d) constructed\n", id); }
    ~Sensor() { std::printf("  Sensor(%d) destroyed\n", id); }
};

static InPlace<Sensor> g_sensor_slot;  // static storage: no heap, no static-init-order surprises

static void demo_containers() {
    std::puts("== 5. StaticVector and placement new ==");
    StaticVector<std::uint16_t, 4> v;
    int accepted = 0;
    for (std::uint16_t i = 0; i < 6; ++i) accepted += v.push_back(static_cast<std::uint16_t>(i * 10)) ? 1 : 0;
    std::printf("  capacity=%zu, accepted=%d of 6, full=%d\n", v.capacity(), accepted, v.full());
    CHECK(accepted == 4 && v.get(4) == nullptr && v.get(3) != nullptr);

    Sensor* s = g_sensor_slot.emplace(7);
    const bool inside = static_cast<const void*>(s) == g_sensor_slot.storage_address();
    CHECK(inside && s->id == 7);
    g_sensor_slot.emplace(8);  // replaces: old object's destructor runs first
    g_sensor_slot.reset();
    CHECK(g_sensor_slot.get() == nullptr);
}

// ---------------------------------------------------------------- 6. hot path allocates nothing
static std::uint32_t hot_path_static(std::uint8_t seed) {
    StaticVector<std::uint8_t, 64> frame;
    for (std::uint8_t i = 0; i < 64; ++i) frame.push_back(static_cast<std::uint8_t>(seed + i));
    return crc32(frame.begin(), frame.size());
}

static std::uint32_t hot_path_heap(std::uint8_t seed) {
    std::vector<std::uint8_t> frame;  // grows: 1,2,4,... = several allocations per call
    for (std::uint8_t i = 0; i < 64; ++i) frame.push_back(static_cast<std::uint8_t>(seed + i));
    return crc32(frame.data(), frame.size());
}

static void demo_alloc_counter() {
    std::puts("== 6. Allocation counter: hot path must not use the heap ==");
    volatile std::uint32_t sink = 0;  // keeps the optimizer from deleting the loops
    constexpr int kIter = 1000;

    alloc::AllocProbe p1;
    for (int i = 0; i < kIter; ++i) sink = sink + hot_path_static(static_cast<std::uint8_t>(i));
    const std::size_t static_allocs = p1.allocs();

    alloc::AllocProbe p2;
    for (int i = 0; i < kIter; ++i) sink = sink + hot_path_heap(static_cast<std::uint8_t>(i));
    const std::size_t heap_allocs = p2.allocs();

    std::printf("  %d iterations: StaticVector path allocs=%zu, std::vector path allocs=%zu (%zu bytes)\n",
                kIter, static_allocs, heap_allocs, p2.bytes_allocated());
    CHECK(static_allocs == 0);
    CHECK(heap_allocs > 0);
    std::printf("  program totals: %zu allocations, %zu frees\n", alloc::allocations(), alloc::deallocations());
}

int main() {
    demo_raii();
    demo_unique_ptr();
    demo_rules();
    demo_constexpr();
    demo_containers();
    demo_alloc_counter();
    std::printf("\n%s (%d failed checks)\n", g_failures == 0 ? "ALL OK" : "FAILURES", g_failures);
    return g_failures == 0 ? 0 : 1;
}
