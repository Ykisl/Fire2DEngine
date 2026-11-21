#pragma once

#include <cstdint>
#include <cstring>

// Чтение и запись полей 128-битного блока BPTC: биты по порядку от младшего
// бита байта 0 (little-endian поток).

namespace Fire2D::IO::Bptc {

class BitReader {
public:
    explicit BitReader(const uint8_t block[16]) {
        std::memcpy(&m_Lo, block, 8);
        std::memcpy(&m_Hi, block + 8, 8);
    }
    uint32_t Read(int bits) {
        uint32_t v = 0;
        for (int i = 0; i < bits; ++i) v |= Bit(m_Pos++) << i;
        return v;
    }
    int Position() const { return m_Pos; }

private:
    uint32_t Bit(int i) const {
        return uint32_t(i < 64 ? (m_Lo >> i) & 1u : (m_Hi >> (i - 64)) & 1u);
    }
    uint64_t m_Lo = 0, m_Hi = 0;
    int      m_Pos = 0;
};

class BitWriter {
public:
    void Write(uint32_t value, int bits) {
        for (int i = 0; i < bits; ++i, ++m_Pos) {
            const uint64_t b = (value >> i) & 1u;
            if (m_Pos < 64) m_Lo |= b << m_Pos;
            else            m_Hi |= b << (m_Pos - 64);
        }
    }
    void Store(uint8_t block[16]) const {
        std::memcpy(block, &m_Lo, 8);
        std::memcpy(block + 8, &m_Hi, 8);
    }
    int Position() const { return m_Pos; }

private:
    uint64_t m_Lo = 0, m_Hi = 0;
    int      m_Pos = 0;
};

} // namespace Fire2D::IO::Bptc
