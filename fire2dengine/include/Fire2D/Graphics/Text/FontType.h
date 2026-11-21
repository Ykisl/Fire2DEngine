#pragma once

#include <cstdint>

namespace Fire2D::Graphics {

// Тип шрифта: как рисуются его глифы.
enum class FontType : uint8_t {
    Sdf    = 0,   // поле расстояний из TTF/OTF: любой размер, поворот, <b> толщиной
    Bitmap = 1,   // растр: свой атлас и/или глифы из атласов спрайтов
};

} // namespace Fire2D::Graphics
