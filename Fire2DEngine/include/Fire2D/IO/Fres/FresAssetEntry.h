#pragma once

#include <cstdint>

namespace Fire2D::IO {

#pragma pack(push, 1)

// Один элемент глобального path-index в .fres: для каждого asset path -
// в какой .fpck он лежит и под каким индексом TOC.
//
// Lookup на runtime: hash_map<asset path, FresAssetEntry*> строится при
// mount, потом O(1) от path → fpckIndex/entryIndex → читаем нужный .fpck.
struct FresAssetEntry {
    uint32_t nameOffset;   // в string pool (asset path, e.g. "Sprites/Player.png")
    uint16_t nameLen;
    uint16_t fpckIndex;    // индекс в FresFpckEntry массиве
    uint32_t entryIndex;   // индекс entry внутри .fpck TOC
    uint32_t reserved;
};
static_assert(sizeof(FresAssetEntry) == 16, "FresAssetEntry layout");

#pragma pack(pop)

} // namespace Fire2D::IO
