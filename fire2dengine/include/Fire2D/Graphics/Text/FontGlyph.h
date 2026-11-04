#pragma once

#include <cstdint>

namespace Fire2D::Graphics {

// Один распакованный glyph, лежащий в Font::m_Glyphs. UV нормализованы в
// текстуре его страницы (Font::Texture(page)), top-down как в PNG (v0 - верх
// глифа, v1 - низ; переворот под GL делает батч). Метрики `w`, `h`, `xoff`,
// `yoff`, `xadvance` - в пикселях при Font::BaseSize.
struct FontGlyph {
    float u0, v0, u1, v1;
    float w, h;
    // Offset от pen position до top-left quad'а (yoff в Y-down stbtt
    // convention; UI слой инвертирует знак при переводе в Y-up).
    float xoff, yoff;
    float xadvance;
    // Страница: 0 - свой атлас шрифта, 1..N - заимствованные атласы спрайтов.
    uint16_t page = 0;
};

} // namespace Fire2D::Graphics
