#pragma once

#include <cstdint>

namespace Fire2D::IO {

#pragma pack(push, 1)

// Header .fsa blob'а (Fire Sprite Atlas). После него идут sprite entries
// и string pool. Сам атласный pixel-blob лежит в **отдельном** .texture
// файле — texturePathOffset/Len ссылается на его entry в string pool
// (relative URI без префикса fres://; Fire2DAtlasc по умолчанию пишет
// "<basename>_atlas").
struct FsaHeader {
    char     magic[4];          // 'F2DA'
    uint16_t version;           // == kFsaBinaryVersion
    uint16_t flags;             // зарезервировано
    uint32_t spriteCount;
    uint32_t texturePathOffset; // в string pool
    uint16_t texturePathLen;
    uint16_t reserved0;
    uint64_t stringPoolOffset;
    uint32_t stringPoolSize;
    uint32_t reserved1;
};
static_assert(sizeof(FsaHeader) == 36, "FsaHeader layout");

#pragma pack(pop)

} // namespace Fire2D::IO
