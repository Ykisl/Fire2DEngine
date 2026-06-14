#pragma once

#include <cstddef>
#include <cstdint>

namespace Fire2D::IO {

namespace detail {

inline constexpr uint32_t kCrc32Polynomial = 0xEDB88320u;

struct Crc32Table {
    uint32_t entries[256];
    constexpr Crc32Table() : entries{} {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int b = 0; b < 8; ++b)
                c = (c & 1u) ? (kCrc32Polynomial ^ (c >> 1)) : (c >> 1);
            entries[i] = c;
        }
    }
};

inline constexpr Crc32Table kCrc32Table{};

} // namespace detail

// CRC32 IEEE 802.3 - для integrity-check .fpck/.fres entries.
// Header-only constexpr table - нужен и Engine'у, и tools, без линковки.
class Crc32 {
public:
    void Reset() { m_State = 0xFFFFFFFFu; }

    void Update(const void* data, std::size_t bytes) {
        const auto* p = static_cast<const uint8_t*>(data);
        uint32_t    s = m_State;
        for (std::size_t i = 0; i < bytes; ++i)
            s = detail::kCrc32Table.entries[(s ^ p[i]) & 0xFFu] ^ (s >> 8);
        m_State = s;
    }

    uint32_t Final() const { return ~m_State; }

    static uint32_t Compute(const void* data, std::size_t bytes) {
        Crc32 c;
        c.Update(data, bytes);
        return c.Final();
    }

private:
    uint32_t m_State = 0xFFFFFFFFu;
};

} // namespace Fire2D::IO
