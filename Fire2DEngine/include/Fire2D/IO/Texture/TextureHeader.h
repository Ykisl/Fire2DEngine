#pragma once

#include "Fire2D/IO/Texture/TextureFormat.h"

#include <cstdint>

namespace Fire2D::IO {

#pragma pack(push, 1)

// Header .texture blob'а. После него идёт mipchain: mip0 = первые
// width*height*bpp байт, mip1 = (width/2)*(height/2)*bpp, и т.д. mipCount раз.
// Если mipCount == 1 — только mip 0.
struct TextureHeader {
    char          magic[4];      // 'F2DT'
    uint16_t      version;       // == kTextureBinaryVersion
    uint16_t      flags;         // TextureFlags bitset
    uint32_t      width;         // mip 0
    uint32_t      height;        // mip 0
    TextureFormat format;
    uint16_t      mipCount;      // 1 = только mip 0; ≥2 = full mipchain
    uint32_t      dataSize;      // суммарный размер mipchain в байтах
    uint32_t      reserved;
};
static_assert(sizeof(TextureHeader) == 28, "TextureHeader layout");

#pragma pack(pop)

} // namespace Fire2D::IO
