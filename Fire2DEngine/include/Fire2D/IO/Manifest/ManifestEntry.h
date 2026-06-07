#pragma once

#include "Fire2D/IO/Manifest/ManifestAssetType.h"

#include <cstdint>

namespace Fire2D::IO {

#pragma pack(push, 1)

// Один ассет в манифесте. Path и group хранятся в общем string pool
// блобa, поля offset/len ссылаются туда.
//
// Priority — relative порядок загрузки (выше = раньше). При sequential
// preload entries сортируются по убыванию priority.
//
// fontPixelSize — only для type == Font. Иначе 0.
struct ManifestEntry {
    ManifestAssetType type;
    uint16_t          priority;       // 0..65535 (выше = раньше)
    uint32_t          pathOffset;
    uint16_t          pathLen;
    uint16_t          groupOffset;    // 0 если no group
    uint16_t          groupLen;
    uint16_t          reserved0;
    float             fontPixelSize;  // type == Font: размер атласа (info-only)
    uint32_t          reserved1;
};
static_assert(sizeof(ManifestEntry) == 24, "ManifestEntry layout");

#pragma pack(pop)

} // namespace Fire2D::IO
