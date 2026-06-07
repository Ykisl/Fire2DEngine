#pragma once

namespace Fire2D::Graphics {

// Один распакованный glyph, лежащий в Font::m_Glyphs. UV нормализованы в
// GL Y-up convention (v0 = bottom, v1 = top). Метрики `w`, `h`, `xoff`,
// `yoff`, `xadvance` — в пикселях при Font::BaseSize.
struct FontGlyph {
    float u0, v0, u1, v1;
    float w, h;
    // Offset от pen position до top-left quad'а (yoff в Y-down stbtt
    // convention; UI слой инвертирует знак при переводе в Y-up).
    float xoff, yoff;
    float xadvance;
};

} // namespace Fire2D::Graphics
