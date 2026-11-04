#pragma once

#include <cstdint>

namespace Fire2D::Graphics {

#pragma pack(push, 1)

// Заголовок .fnt blob'а. Лежит в начале файла, дальше идут таблицы глифов,
// кернинга, заимствованных атласов, пул строк и пиксели своего атласа (см.
// Graphics/Text/FontBinary.h).
struct FontBinaryHeader {
    char     magic[8];
    uint32_t version;

    uint32_t atlasWidth;    // свой атлас (страница 0); 0 x 0 - своих пикселей нет
    uint32_t atlasHeight;
    float    pixelSize;     // baseSize = ascent - descent: под этот размер пёкся атлас

    float    ascent;        // pixels at baseSize (>0)
    float    descent;       // pixels at baseSize (<0, stbtt convention)
    float    lineGap;       // pixels at baseSize

    uint32_t glyphCount;

    uint32_t flags;         // битмаска (см. FontBinaryFlags.h)
    int32_t  sdfPadding;    // pixels - spread SDF атласа (0 для растра)
    uint32_t kerningCount;  // FontBinaryKerning[kerningCount] за glyph table
    uint32_t type;          // kFontType_* (FontBinaryFlags.h)
    uint32_t atlasRefCount; // FontBinaryAtlasRef[atlasRefCount] - страницы 1..N
    uint32_t stringPoolSize;// пути атласов (UTF-8) после таблицы атласов
};
static_assert(sizeof(FontBinaryHeader) == 64, "FontBinaryHeader layout");

// Пара кернинга: сдвиг пера между first и second (pixels at baseSize,
// обычно < 0 - "AV", "To").
struct FontBinaryKerning {
    uint32_t first;
    uint32_t second;
    float    amount;
};
static_assert(sizeof(FontBinaryKerning) == 12, "FontBinaryKerning layout");

// Заимствованная страница: атлас спрайтов (.spriteatlas), глифы которого шрифт
// рисует его же текстурой. Путь - от папки шрифта, без расширения ("HudSprites",
// "../Sprites/Hud"); width x height - текстура, под которую считаны UV.
struct FontBinaryAtlasRef {
    uint32_t width;
    uint32_t height;
    uint32_t pathOffset;    // в пуле строк
    uint32_t pathLength;
};
static_assert(sizeof(FontBinaryAtlasRef) == 16, "FontBinaryAtlasRef layout");

#pragma pack(pop)

} // namespace Fire2D::Graphics
