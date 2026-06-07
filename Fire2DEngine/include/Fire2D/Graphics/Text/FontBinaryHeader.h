#pragma once

#include <cstdint>

namespace Fire2D::Graphics {

#pragma pack(push, 1)

// Заголовок .fnt blob'а. Лежит в начале файла, дальше идут glyph table +
// raw atlas pixels (см. Graphics/Text/FontBinary.h).
struct FontBinaryHeader {
    char     magic[8];
    uint32_t version;

    uint32_t atlasWidth;
    uint32_t atlasHeight;
    float    pixelSize;     // baseSize, под которую пёкли атлас

    float    ascent;        // pixels at baseSize (>0)
    float    descent;       // pixels at baseSize (<0, stbtt convention)
    float    lineGap;       // pixels at baseSize

    uint32_t glyphCount;

    uint32_t flags;         // битмаска (см. FontBinaryFlags.h)
    int32_t  sdfPadding;    // pixels — spread SDF атласа (0 для raster)
};
static_assert(sizeof(FontBinaryHeader) == 48, "FontBinaryHeader layout");

#pragma pack(pop)

} // namespace Fire2D::Graphics
