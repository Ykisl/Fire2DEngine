#pragma once

#include <cstdint>

namespace Fire2D::IO {

#pragma pack(push, 1)

// Header .fres файла. После него идёт fpck-table, asset-index, string pool
// и опциональные inline .fpck blob'ы.
struct FresHeader {
    char     magic[4];          // 'FRES'
    uint16_t version;           // == kFresBinaryVersion
    uint16_t flags;             // зарезервировано
    uint32_t fpckCount;
    uint32_t assetCount;
    uint32_t stringPoolSize;
    uint64_t stringPoolOffset;  // абс. offset string pool
    uint32_t reserved;
};
static_assert(sizeof(FresHeader) == 32, "FresHeader layout");

#pragma pack(pop)

} // namespace Fire2D::IO
