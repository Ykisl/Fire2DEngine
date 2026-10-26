#pragma once

#include <cstdint>

namespace Fire2D::IO {

#pragma pack(push, 1)

// Описание одного .fpck в .fres: где он лежит (inline / external),
// его размер и CRC для integrity. Имя - в общем string pool, по
// nameOffset/nameLen.
struct FresFpckEntry {
    uint32_t nameOffset;   // в string pool. Для External = относ. путь к .fpck
                           // рядом с .fres. Для Inline = логическое имя.
    uint16_t nameLen;
    uint16_t flags;        // FresFpckFlags bitset
    uint32_t crc32;        // CRC всего .fpck blob'а (integrity)
    uint32_t reserved;
    uint64_t fileOffset;   // абс. offset в .fres (Inline) или 0 (External)
    uint64_t fileSize;     // размер .fpck blob'а
    uint64_t reserved2;
};
static_assert(sizeof(FresFpckEntry) == 40, "FresFpckEntry layout");

#pragma pack(pop)

} // namespace Fire2D::IO
