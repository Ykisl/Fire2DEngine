#pragma once

#include <cstdint>

namespace Fire2D::IO {

#pragma pack(push, 1)

// Header .manifest blob'а. После него идут entries и string pool.
struct ManifestHeader {
    char     magic[4];          // 'F2DM'
    uint16_t version;           // == kManifestBinaryVersion
    uint16_t flags;             // зарезервировано
    uint32_t entryCount;
    uint32_t stringPoolSize;
    uint64_t stringPoolOffset;  // абс. offset string pool в blob'е
    uint32_t reserved;
};
static_assert(sizeof(ManifestHeader) == 28, "ManifestHeader layout");

#pragma pack(pop)

} // namespace Fire2D::IO
