#pragma once

#include <cstdint>

namespace Fire2D::Graphics {

#pragma pack(push, 1)

// Запись одного глифа в .fnt blob'е. Следуют сразу за FontBinaryHeader'ом,
// glyphCount штук. UV нормализованы в GL Y-up convention, метрики — в
// пикселях при FontBinaryHeader::pixelSize.
struct FontBinaryGlyph {
    uint32_t codepoint;
    float    u0, v0, u1, v1;
    float    w, h;
    float    xoff, yoff;
    float    xadvance;
};
static_assert(sizeof(FontBinaryGlyph) == 40, "FontBinaryGlyph layout");

#pragma pack(pop)

} // namespace Fire2D::Graphics
