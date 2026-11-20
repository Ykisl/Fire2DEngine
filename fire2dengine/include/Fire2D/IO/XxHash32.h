#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace Fire2D::IO {

// xxHash32 (Yann Collet) - быстрый некриптографический хеш: контрольные суммы
// кадра LZ4 (.lz4), ключи кэшей, сравнение содержимого. Header-only, как Crc32.
//
//   const uint32_t h = XxHash32::Compute(data, size);          // seed 0
//   const uint32_t k = XxHash32::Compute(text.data(), text.size(), 42);
class XxHash32 {
public:
    static uint32_t Compute(const void* data, std::size_t bytes, uint32_t seed = 0) {
        const auto* p   = static_cast<const uint8_t*>(data);
        const auto* end = p + bytes;
        uint32_t h;

        if (bytes >= 16) {
            const uint8_t* const limit = end - 16;
            uint32_t v1 = seed + kPrime1 + kPrime2;
            uint32_t v2 = seed + kPrime2;
            uint32_t v3 = seed;
            uint32_t v4 = seed - kPrime1;
            do {
                v1 = Round(v1, Read32(p));      p += 4;
                v2 = Round(v2, Read32(p));      p += 4;
                v3 = Round(v3, Read32(p));      p += 4;
                v4 = Round(v4, Read32(p));      p += 4;
            } while (p <= limit);
            h = Rotl(v1, 1) + Rotl(v2, 7) + Rotl(v3, 12) + Rotl(v4, 18);
        } else {
            h = seed + kPrime5;
        }

        h += static_cast<uint32_t>(bytes);
        while (end - p >= 4) {
            h += Read32(p) * kPrime3;
            h  = Rotl(h, 17) * kPrime4;
            p += 4;
        }
        while (p < end) {
            h += uint32_t(*p++) * kPrime5;
            h  = Rotl(h, 11) * kPrime1;
        }

        h ^= h >> 15;  h *= kPrime2;
        h ^= h >> 13;  h *= kPrime3;
        h ^= h >> 16;
        return h;
    }

private:
    static constexpr uint32_t kPrime1 = 0x9E3779B1u;
    static constexpr uint32_t kPrime2 = 0x85EBCA77u;
    static constexpr uint32_t kPrime3 = 0xC2B2AE3Du;
    static constexpr uint32_t kPrime4 = 0x27D4EB2Fu;
    static constexpr uint32_t kPrime5 = 0x165667B1u;

    static uint32_t Rotl(uint32_t x, int r) { return (x << r) | (x >> (32 - r)); }
    // Little-endian, как в спецификации (на big-endian платформе - побайтно).
    static uint32_t Read32(const uint8_t* p) {
        return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
    }
    static uint32_t Round(uint32_t acc, uint32_t input) {
        acc += input * kPrime2;
        acc  = Rotl(acc, 13);
        return acc * kPrime1;
    }
};

} // namespace Fire2D::IO
