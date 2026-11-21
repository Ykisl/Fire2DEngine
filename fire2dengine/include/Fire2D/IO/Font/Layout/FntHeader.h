#pragma once

#include <cstdint>

namespace Fire2D::IO {

#pragma pack(push, 1)

// Заголовок .fnt. Лежит в начале файла, дальше идут таблицы глифов, кернинга,
// заимствованных атласов, пул строк и пиксели своего атласа (раскладка - в
// IO/Font/FontSerialization.h).
struct FntHeader {
    char     magic[8];
    uint32_t version;

    uint32_t atlasWidth;    // свой атлас (страница 0); 0 x 0 - своих пикселей нет
    uint32_t atlasHeight;
    float    pixelSize;     // baseSize = ascent - descent: под этот размер пёкся атлас

    float    ascent;        // pixels at baseSize (>0)
    float    descent;       // pixels at baseSize (<0, stbtt convention)
    float    lineGap;       // pixels at baseSize

    uint32_t glyphCount;

    uint32_t flags;         // битмаска (см. FntFlags.h)
    int32_t  sdfPadding;    // pixels - spread SDF атласа (0 для растра)
    uint32_t kerningCount;  // FntKerning[kerningCount] за glyph table
    uint32_t type;          // kFntType_* (FntFlags.h)
    uint32_t atlasRefCount; // FntAtlasRef[atlasRefCount] - страницы 1..N
    uint32_t stringPoolSize;// пути атласов (UTF-8) после таблицы атласов
};
static_assert(sizeof(FntHeader) == 64, "FntHeader layout");

// Пара кернинга: сдвиг пера между first и second (pixels at baseSize,
// обычно < 0 - "AV", "To").
struct FntKerning {
    uint32_t first;
    uint32_t second;
    float    amount;
};
static_assert(sizeof(FntKerning) == 12, "FntKerning layout");

// Заимствованная страница: атлас спрайтов (.spriteatlas), глифы которого шрифт
// рисует его же текстурой. Путь - от папки шрифта, без расширения ("HudSprites",
// "../Sprites/Hud"); width x height - текстура, под которую считаны UV.
struct FntAtlasRef {
    uint32_t width;
    uint32_t height;
    uint32_t pathOffset;    // в пуле строк
    uint32_t pathLength;
};
static_assert(sizeof(FntAtlasRef) == 16, "FntAtlasRef layout");

#pragma pack(pop)

} // namespace Fire2D::IO
