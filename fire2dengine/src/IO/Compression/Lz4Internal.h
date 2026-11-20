#pragma once

// Общее для блока и кадра LZ4: константы формата и декод с "префиксом" (для
// связанных блоков кадра совпадения ссылаются на уже распакованные данные
// предыдущих блоков). Не публичный заголовок.

#include "Fire2D/IO/Compression/CompressionLevel.h"

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace Fire2D::IO::Compression::Lz4::detail {

// Формат блока LZ4 (lz4_Block_format.md):
inline constexpr std::size_t kMinMatch     = 4;      // минимальная длина совпадения
inline constexpr std::size_t kLastLiterals = 5;      // последние 5 байт блока - всегда литералы
inline constexpr std::size_t kMfLimit      = 12;     // последнее совпадение начинается >= 12 байт до конца
inline constexpr std::size_t kMaxDistance  = 65535;  // смещение - 2 байта
inline constexpr std::size_t kWindow       = 65536;  // окно истории (связанные блоки кадра)

// Декод одного блока в dst[0, capacity). Совпадения могут ссылаться назад на
// prefixSize байт ПЕРЕД dst (dst - prefixSize .. dst - 1 - уже распакованное).
// Возвращает число записанных байт или -1 при повреждении. Безопасен на любом
// входе: не читает за src + srcSize, не пишет за dst + capacity.
std::ptrdiff_t DecodeBlock(const uint8_t* src, std::size_t srcSize,
                           uint8_t* dst, std::size_t capacity, std::size_t prefixSize);

// Сжатие одного блока (CompressBlock без проверки kMaxBlockInput). 0 - не влезло.
std::size_t EncodeBlock(const uint8_t* src, std::size_t srcSize,
                        uint8_t* dst, std::size_t capacity, CompressionLevel level);

inline uint32_t Read32(const uint8_t* p) {
    uint32_t v;
    std::memcpy(&v, p, 4);
    return v;
}

inline uint16_t ReadLE16(const uint8_t* p) { return uint16_t(p[0] | (p[1] << 8)); }
inline uint32_t ReadLE32(const uint8_t* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}
inline uint64_t ReadLE64(const uint8_t* p) {
    return uint64_t(ReadLE32(p)) | (uint64_t(ReadLE32(p + 4)) << 32);
}

} // namespace Fire2D::IO::Compression::Lz4::detail
