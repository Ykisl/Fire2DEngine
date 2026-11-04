#pragma once

#include <cstdint>

namespace Fire2D::Graphics {

#pragma pack(push, 1)

// Запись одного глифа в .fnt blob'е. Следуют сразу за FontBinaryHeader'ом,
// glyphCount штук. UV нормализованы в текстуре своей страницы, top-down как в
// PNG (v0 - верхняя кромка глифа, v1 - нижняя; переворот под GL делает батч),
// метрики - в пикселях при FontBinaryHeader::pixelSize.
struct FontBinaryGlyph {
    uint32_t codepoint;
    float    u0, v0, u1, v1;
    float    w, h;
    float    xoff, yoff;
    float    xadvance;
    uint16_t page;          // 0 - свой атлас, 1..N - FontBinaryAtlasRef[page - 1]
    uint16_t reserved;
};
static_assert(sizeof(FontBinaryGlyph) == 44, "FontBinaryGlyph layout");

#pragma pack(pop)

} // namespace Fire2D::Graphics
