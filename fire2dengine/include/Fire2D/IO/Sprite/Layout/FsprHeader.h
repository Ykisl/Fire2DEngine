#pragma once

#include <cstdint>

namespace Fire2D::IO {

#pragma pack(push, 1)

// Header .fspr blob'а (Fire Sprite Single). После него идёт string pool.
// Standalone sprite - одна PNG → одна .ftex + одна .fspr с metadata
// (name, pivot, pixelSize, ссылка на .ftex). В отличие от .fsa,
// который описывает N sprites в одном packed atlas.
//
// LAYOUT (little-endian, packed):
//   FsprHeader (56 B)
//   StringPool (UTF-8: sprite name + texture URI)
//
// Runtime: AssetManager::LoadSprite → парсит → LoadTexture(texturePath) →
// строит AtlasSprite { texture, uvRect={0,0,1,1}, pixelSize, pivot } →
// registers в global sprite registry под именем `name`.
struct FsprHeader {
    char     magic[4];          // 'F2SP'
    uint16_t version;           // == kFsprBinaryVersion
    uint16_t flags;             // зарезервировано
    uint32_t nameOffset;        // в string pool - sprite name для registry
    uint16_t nameLen;
    uint16_t reserved0;
    uint32_t texturePathOffset; // в string pool - URI для Assets::LoadTexture
    uint16_t texturePathLen;
    uint16_t reserved1;
    float    pivotX;            // 0..1, Y-up (как у AtlasSprite::pivot)
    float    pivotY;
    uint32_t pixelW;            // оригинальный размер sprite'а в пикселях
    uint32_t pixelH;
    uint64_t stringPoolOffset;
    uint32_t stringPoolSize;
    uint32_t reserved2;
};
static_assert(sizeof(FsprHeader) == 56, "FsprHeader layout");

// Version 2 only, between FsprHeader and the string pool.
struct FsprRegion {
    float x, y, width, height, pixelsPerUnit;
};
static_assert(sizeof(FsprRegion) == 20);

#pragma pack(pop)

} // namespace Fire2D::IO
