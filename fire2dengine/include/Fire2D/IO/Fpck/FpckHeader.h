#pragma once

#include <cstdint>

namespace Fire2D::IO {

#pragma pack(push, 1)

// Header .fpck blob'а. Лежит в начале файла (или в начале inline-блока
// внутри .fres). Описывает где TOC, string pool и data blob.
struct FpckHeader {
    char     magic[4];          // 'FPCK'
    uint16_t version;           // == kFpckBinaryVersion
    uint16_t flags;             // зарезервировано
    uint32_t entryCount;        // элементов в TOC
    uint32_t reserved0;
    uint64_t stringPoolOffset;  // абс. offset name-pool
    uint32_t stringPoolSize;    // байт name-pool
    uint32_t reserved1;
};
static_assert(sizeof(FpckHeader) == 32, "FpckHeader layout");

#pragma pack(pop)

} // namespace Fire2D::IO
