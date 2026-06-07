#pragma once

#include "Fire2D/IO/Fpck/FpckCodec.h"

#include <cstdint>

namespace Fire2D::IO {

#pragma pack(push, 1)

// Один элемент TOC .fpck. Указывает на name в string pool и data blob
// в самом конце .fpck файла. crc32 берётся с RAW данных (после
// decompression) — чтобы integrity-check был независим от кодека.
struct FpckEntry {
    uint32_t  nameOffset;     // offset в string pool
    uint16_t  nameLen;        // байт UTF-8 (без null-терминатора)
    FpckCodec codec;
    uint32_t  crc32;          // CRC32 RAW-данных
    uint32_t  rawSize;        // размер raw данных
    uint64_t  dataOffset;     // абс. offset compressed-блока
    uint32_t  compressedSize; // == rawSize если codec == Raw
    uint32_t  reserved;       // выравнивание
};
static_assert(sizeof(FpckEntry) == 32, "FpckEntry layout");

#pragma pack(pop)

} // namespace Fire2D::IO
