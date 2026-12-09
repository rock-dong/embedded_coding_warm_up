#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

namespace lab08 {

// The 256-entry CRC-32 (IEEE, reflected) table is built by the compiler and lands in .rodata (flash).
constexpr std::array<std::uint32_t, 256> make_crc32_table() {
    std::array<std::uint32_t, 256> t{};
    for (std::uint32_t i = 0; i < 256u; ++i) {
        std::uint32_t c = i;
        for (int k = 0; k < 8; ++k) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
        t[i] = c;
    }
    return t;
}
inline constexpr std::array<std::uint32_t, 256> kCrc32Table = make_crc32_table();

constexpr std::uint32_t crc32(const std::uint8_t* data, std::size_t n) {
    std::uint32_t crc = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < n; ++i) crc = kCrc32Table[(crc ^ data[i]) & 0xFFu] ^ (crc >> 8);
    return ~crc;
}

constexpr std::uint32_t crc32(const char* s, std::size_t n) {
    std::uint32_t crc = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < n; ++i)
        crc = kCrc32Table[(crc ^ static_cast<std::uint8_t>(s[i])) & 0xFFu] ^ (crc >> 8);
    return ~crc;
}

// Compile-time checks: the build fails if the table or algorithm is wrong.
static_assert(kCrc32Table[0] == 0x00000000u && kCrc32Table[1] == 0x77073096u, "bad CRC table");
static_assert(crc32("123456789", 9) == 0xCBF43926u, "CRC-32 check value mismatch");
static_assert(sizeof(kCrc32Table) == 1024, "table should be 256 x 4 bytes");

}  // namespace lab08
