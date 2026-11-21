#pragma once

#include "Fire2D/IO/Texture/TextureFormat.h"

#include <cstdint>

namespace Fire2D::IO {

#pragma pack(push, 1)

// Заголовок запечённой текстуры (.ftex). За ним - уровни подряд, mip 0 первым,
// каждый TextureLevelBytes(format, w, h) байт; всего dataSize. Читает и пишет -
// TextureSerialization.h.
struct TextureHeader {
    char          magic[4];      // 'F2DT'
    uint16_t      version;       // <= kTextureBinaryVersion
    uint16_t      flags;         // TextureFlags + фильтр (биты 3-4)
    uint32_t      width;         // mip 0
    uint32_t      height;        // mip 0
    TextureFormat format;
    uint16_t      mipCount;      // 1 - только mip 0
    uint32_t      dataSize;      // байт всех уровней
    uint32_t      reserved;
};
static_assert(sizeof(TextureHeader) == 28, "TextureHeader layout");

#pragma pack(pop)

} // namespace Fire2D::IO
