// Распаковка блока LZ4. Последовательность = токен (4 бита длины литералов,
// 4 бита длины совпадения - 4), литералы, 2 байта смещения (LE), продолжения
// длин байтами 255. Последняя последовательность - только литералы.

#include "Fire2D/IO/Compression/Lz4.h"
#include "Lz4Internal.h"

namespace Fire2D::IO::Compression::Lz4 {

namespace detail {

namespace {

// Фиксированная копия: при запасе в буферах копируем 16 байт без ветвлений по
// длине, лишнее перезапишется следующими данными (за oend не пишем никогда).
constexpr std::size_t kChunk = 16;

// Длина 15 в токене продолжается байтами: 255 - ещё, < 255 - последний.
// false - вход кончился посреди длины.
bool ReadLength(const uint8_t*& ip, const uint8_t* iend, std::size_t& length) {
    uint8_t b;
    do {
        if (ip >= iend) return false;
        b = *ip++;
        length += b;
    } while (b == 255);
    return true;
}

} // namespace

std::ptrdiff_t DecodeBlock(const uint8_t* src, std::size_t srcSize,
                           uint8_t* dst, std::size_t capacity, std::size_t prefixSize) {
    const uint8_t* ip   = src;
    const uint8_t* iend = src + srcSize;
    uint8_t*       op   = dst;
    uint8_t* const oend = dst + capacity;
    const uint8_t* const low = dst - prefixSize;   // самое раннее, куда может смотреть совпадение

    for (;;) {
        if (ip >= iend) return -1;                 // нужен токен
        const uint8_t token = *ip++;

        // --- литералы ---
        std::size_t litLen = token >> 4;
        if (litLen == 15 && !ReadLength(ip, iend, litLen)) return -1;
        if (litLen > std::size_t(iend - ip) || litLen > std::size_t(oend - op)) return -1;
        if (litLen <= kChunk && iend - ip >= std::ptrdiff_t(kChunk) && oend - op >= std::ptrdiff_t(kChunk)) {
            std::memcpy(op, ip, kChunk);           // короткий хвост: фиксированная копия с запасом
        } else if (litLen) {
            std::memcpy(op, ip, litLen);
        }
        op += litLen;
        ip += litLen;
        if (ip == iend) break;                     // последняя последовательность - только литералы

        // --- совпадение ---
        if (iend - ip < 2) return -1;
        const std::size_t offset = ReadLE16(ip);
        ip += 2;
        if (offset == 0 || offset > std::size_t(op - low)) return -1;

        std::size_t matchLen = token & 15;
        if (matchLen == 15 && !ReadLength(ip, iend, matchLen)) return -1;
        matchLen += kMinMatch;
        if (matchLen > std::size_t(oend - op)) return -1;

        const uint8_t* match = op - offset;
        if (offset >= kChunk && std::size_t(oend - op) >= matchLen + kChunk) {
            // Источник не ближе куска: копии по 16 байт с запасом в выходе.
            for (std::size_t k = 0; k < matchLen; k += kChunk) std::memcpy(op + k, match + k, kChunk);
        } else if (offset >= matchLen) {
            std::memcpy(op, match, matchLen);      // не перекрывается
        } else {
            // Перекрытие: выход периодичен с периодом offset. Берём источник на
            // кратном периоде d >= 8 - тогда 8-байтные куски не пересекаются.
            // Первые d - offset байт - побайтно, пока перед op не наберётся d байт узора.
            std::size_t d = offset;
            while (d < 8) d += offset;
            std::size_t k = 0;
            for (; k < d - offset && k < matchLen; ++k) op[k] = op[k - offset];
            for (; k + 8 <= matchLen; k += 8) std::memcpy(op + k, op + k - d, 8);
            for (; k < matchLen; ++k) op[k] = op[k - offset];
        }
        op += matchLen;
    }
    return op - dst;
}

} // namespace detail

bool DecompressBlock(const void* src, std::size_t srcSize, void* dst, std::size_t dstSize) {
    if (!src || (!dst && dstSize > 0)) return false;
    const std::ptrdiff_t n = detail::DecodeBlock(static_cast<const uint8_t*>(src), srcSize,
                                                 static_cast<uint8_t*>(dst), dstSize, 0);
    return n >= 0 && std::size_t(n) == dstSize;
}

} // namespace Fire2D::IO::Compression::Lz4
