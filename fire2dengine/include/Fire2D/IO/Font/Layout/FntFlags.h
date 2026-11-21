#pragma once

#include <cstdint>

namespace Fire2D::IO {

// FntHeader::type - тип шрифта (значения = Graphics::FontType).
enum : uint32_t {
    // SDF: атлас хранит signed distance (0.5 = кромка), рисуется SDF_Text
    // шейдером со smoothstep - любой размер и поворот. Только свой атлас.
    kFntType_Sdf    = 0,
    // Растр, рисуется как спрайты. Глифы - из своего атласа (TTF / листы /
    // BMFont / отдельные картинки) и/или из заимствованных атласов спрайтов.
    kFntType_Bitmap = 1,
};

// Биты для FntHeader::flags.
enum : uint32_t {
    // Свой атлас RGBA8 (цветные глифы листа / BMFont / картинок). Без флага -
    // R8 alpha: глиф белый, красится цветом текста.
    kFntFlag_RGBA  = 1u << 0,
    // Пиксельный шрифт: Nearest-фильтр, целочисленный масштаб и привязка
    // глифов к пикселям экрана (Text / TextRenderer). Без флага - Linear.
    kFntFlag_Pixel = 1u << 1,
};

} // namespace Fire2D::IO
