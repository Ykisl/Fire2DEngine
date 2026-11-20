// Сжатие блока LZ4. Fast - один кандидат из хеш-таблицы (как LZ4 по умолчанию),
// High/Max - цепочки совпадений по окну 64 КБ + ленивый выбор (как LZ4 HC).
//
// Правила конца блока (их проверяет любой LZ4-декодер): последние 5 байт - литералы,
// последнее совпадение начинается не позже чем за 12 байт до конца.

#include "Fire2D/IO/Compression/Lz4.h"
#include "Lz4Internal.h"

#include <algorithm>
#include <bit>
#include <vector>

namespace Fire2D::IO::Compression::Lz4 {

namespace detail {

namespace {

// Хеш 4 байт (Knuth): старшие биты произведения.
inline uint32_t Hash4(uint32_t v, int bits) { return (v * 2654435761u) >> (32 - bits); }

// Сколько байт совпадает у a и b, не заходя за limit (по 8 байт, хвост побайтно).
inline std::size_t Count(const uint8_t* a, const uint8_t* b, const uint8_t* limit) {
    const uint8_t* const start = a;
    while (limit - a >= 8) {
        uint64_t x, y;
        std::memcpy(&x, a, 8);
        std::memcpy(&y, b, 8);
        if (const uint64_t diff = x ^ y) {
            if constexpr (std::endian::native == std::endian::little)
                return std::size_t(a - start) + std::size_t(std::countr_zero(diff) >> 3);
            else
                return std::size_t(a - start) + std::size_t(std::countl_zero(diff) >> 3);
        }
        a += 8; b += 8;
    }
    while (a < limit && *a == *b) { ++a; ++b; }
    return std::size_t(a - start);
}

// Запись последовательностей с проверкой места.
struct Writer {
    uint8_t* op;
    uint8_t* oend;

    bool Length(std::size_t extra) {               // продолжение длины после 15
        while (extra >= 255) {
            if (op >= oend) return false;
            *op++ = 255;
            extra -= 255;
        }
        if (op >= oend) return false;
        *op++ = uint8_t(extra);
        return true;
    }

    // Литералы [lit, lit + litLen), затем совпадение (offset, matchLen >= 4) или
    // ничего (matchLen == 0 - последняя последовательность блока).
    bool Sequence(const uint8_t* lit, std::size_t litLen, std::size_t offset, std::size_t matchLen) {
        if (op >= oend) return false;
        uint8_t* token = op++;
        uint8_t  t     = 0;
        if (litLen >= 15) {
            t = 15 << 4;
            if (!Length(litLen - 15)) return false;
        } else {
            t = uint8_t(litLen << 4);
        }
        if (litLen > std::size_t(oend - op)) return false;
        if (litLen) std::memcpy(op, lit, litLen);
        op += litLen;
        if (matchLen) {
            if (oend - op < 2) return false;
            *op++ = uint8_t(offset & 0xFF);
            *op++ = uint8_t(offset >> 8);
            const std::size_t ml = matchLen - kMinMatch;
            if (ml >= 15) {
                t |= 15;
                if (!Length(ml - 15)) return false;
            } else {
                t |= uint8_t(ml);
            }
        }
        *token = t;
        return true;
    }
};

// Размер хеш-таблицы по входу: маленьким блокам (пакеты, сейвы) - маленькая
// таблица, чтобы не обнулять сотни КБ ради сотни байт.
int HashBits(std::size_t n, int maxBits) {
    int bits = 10;
    while (bits < maxBits && (std::size_t(1) << bits) < n) ++bits;
    return bits;
}

// ---- Fast: один кандидат, ускорение по несжимаемым участкам ----

std::size_t EncodeFast(const uint8_t* src, std::size_t n, uint8_t* dst, std::size_t cap) {
    Writer w{ dst, dst + cap };
    std::size_t anchor = 0;

    if (n > kMfLimit) {
        const int bits = HashBits(n, 16);
        std::vector<uint32_t> table(std::size_t(1) << bits, 0);
        const std::size_t mflimit    = n - kMfLimit;      // совпадение начинается до этой позиции
        const uint8_t*    matchlimit = src + n - kLastLiterals;

        std::size_t ip = 1;
        table[Hash4(Read32(src), bits)] = 0;
        unsigned attempts = 1u << 6;
        while (ip < mflimit) {
            const uint32_t seq = Read32(src + ip);
            const uint32_t h   = Hash4(seq, bits);
            std::size_t    ref = table[h];
            table[h] = uint32_t(ip);

            if (ref < ip && ip - ref <= kMaxDistance && Read32(src + ref) == seq) {
                while (ip > anchor && ref > 0 && src[ip - 1] == src[ref - 1]) { --ip; --ref; }
                const std::size_t len = kMinMatch + Count(src + ip + kMinMatch, src + ref + kMinMatch, matchlimit);
                if (!w.Sequence(src + anchor, ip - anchor, ip - ref, len)) return 0;
                ip += len;
                anchor = ip;
                if (ip - 2 < mflimit) table[Hash4(Read32(src + ip - 2), bits)] = uint32_t(ip - 2);
                attempts = 1u << 6;
                continue;
            }
            ip += attempts++ >> 6;                       // чем дольше нет совпадений, тем больше шаг
        }
    }
    if (!w.Sequence(src + anchor, n - anchor, 0, 0)) return 0;
    return std::size_t(w.op - dst);
}

// ---- High / Max: цепочки совпадений по окну + ленивый выбор ----

struct ChainParams {
    int         maxAttempts;   // сколько кандидатов цепочки проверять
    std::size_t niceLength;    // совпадение такой длины - достаточно, дальше не искать
    bool        lazy2;         // смотреть вперёд на 2 позиции, а не на 1
};

class ChainMatcher {
public:
    ChainMatcher(const uint8_t* src, std::size_t n, ChainParams p)
        : m_Src(src), m_P(p), m_Bits(HashBits(n, 17)),
          m_Head(std::size_t(1) << m_Bits, -1), m_Chain(kWindow, -1) {}

    // Вставить позиции [m_Next, upTo) в цепочки.
    void InsertUpTo(std::size_t upTo) {
        for (; m_Next < upTo; ++m_Next) {
            const uint32_t h = Hash4(Read32(m_Src + m_Next), m_Bits);
            m_Chain[m_Next & (kWindow - 1)] = m_Head[h];
            m_Head[h] = int32_t(m_Next);
        }
    }

    // Самое длинное совпадение для ip (позиции до ip уже вставлены). len 0 - нет.
    void Find(std::size_t ip, const uint8_t* limit, std::size_t& len, std::size_t& offset) const {
        len = 0; offset = 0;
        const uint32_t seq = Read32(m_Src + ip);
        int32_t cand = m_Head[Hash4(seq, m_Bits)];
        for (int attempts = m_P.maxAttempts; cand >= 0 && attempts > 0; --attempts) {
            const std::size_t c = std::size_t(cand);
            if (ip - c > kMaxDistance) break;
            // Быстрый отсев: байт на позиции текущей длины должен совпасть.
            if (m_Src[c + len] == m_Src[ip + len] && Read32(m_Src + c) == seq) {
                const std::size_t l = kMinMatch + Count(m_Src + ip + kMinMatch, m_Src + c + kMinMatch, limit);
                if (l > len) {
                    len = l;
                    offset = ip - c;
                    if (l >= m_P.niceLength || m_Src + ip + l >= limit) break;
                }
            }
            const int32_t next = m_Chain[c & (kWindow - 1)];
            if (next >= cand) break;                     // слот перезаписан более новой позицией
            cand = next;
        }
    }

private:
    const uint8_t*       m_Src;
    ChainParams          m_P;
    int                  m_Bits;
    std::vector<int32_t> m_Head;
    std::vector<int32_t> m_Chain;
    std::size_t          m_Next = 0;
};

std::size_t EncodeChain(const uint8_t* src, std::size_t n, uint8_t* dst, std::size_t cap, ChainParams p) {
    Writer w{ dst, dst + cap };
    std::size_t anchor = 0;

    if (n > kMfLimit) {
        ChainMatcher m(src, n, p);
        const std::size_t mflimit    = n - kMfLimit;
        const uint8_t*    matchlimit = src + n - kLastLiterals;

        std::size_t ip = 0;
        while (ip < mflimit) {
            m.InsertUpTo(ip);
            std::size_t len, off;
            m.Find(ip, matchlimit, len, off);
            if (len < kMinMatch) { ++ip; continue; }

            // Ленивый выбор: следующая позиция даёт совпадение длиннее - литерал и
            // туда (lazy2: через одну - если длиннее хотя бы на 2, окупает 2 литерала).
            while (ip + 1 < mflimit) {
                m.InsertUpTo(ip + 1);
                std::size_t len2, off2;
                m.Find(ip + 1, matchlimit, len2, off2);
                if (len2 > len) { ++ip; len = len2; off = off2; continue; }
                if (p.lazy2 && ip + 2 < mflimit) {
                    m.InsertUpTo(ip + 2);
                    m.Find(ip + 2, matchlimit, len2, off2);
                    if (len2 > len + 1) { ip += 2; len = len2; off = off2; continue; }
                }
                break;
            }
            // Добрать назад в литералы.
            while (ip > anchor && ip > off && src[ip - 1] == src[ip - 1 - off]) { --ip; ++len; }

            if (!w.Sequence(src + anchor, ip - anchor, off, len)) return 0;
            ip += len;
            anchor = ip;
        }
    }
    if (!w.Sequence(src + anchor, n - anchor, 0, 0)) return 0;
    return std::size_t(w.op - dst);
}

} // namespace

std::size_t EncodeBlock(const uint8_t* src, std::size_t srcSize,
                        uint8_t* dst, std::size_t capacity, CompressionLevel level) {
    switch (level) {
        case CompressionLevel::High: return EncodeChain(src, srcSize, dst, capacity, { 64, 256, false });
        case CompressionLevel::Max:  return EncodeChain(src, srcSize, dst, capacity, { 4096, 4096, true });
        case CompressionLevel::Fast:
        default:                     return EncodeFast(src, srcSize, dst, capacity);
    }
}

} // namespace detail

std::size_t CompressBound(std::size_t srcSize) {
    return srcSize > kMaxBlockInput ? 0 : srcSize + srcSize / 255 + 16;
}

std::size_t CompressBlock(const void* src, std::size_t srcSize, void* dst, std::size_t dstCapacity,
                          CompressionLevel level) {
    if (srcSize > kMaxBlockInput || !dst || (!src && srcSize > 0)) return 0;
    return detail::EncodeBlock(static_cast<const uint8_t*>(src), srcSize,
                               static_cast<uint8_t*>(dst), dstCapacity, level);
}

} // namespace Fire2D::IO::Compression::Lz4
