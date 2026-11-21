#pragma once

#include "Fire2D/Math/Rect.h"
#include "Fire2D/Math/Vec2.h"

#include <cstdint>
#include <string>

namespace Fire2D::IO {

// Один спрайт в текстуре атласа (Unity SpriteRect): имя, прямоугольник UV,
// размер в пикселях и pivot.
struct SpriteRect {
    std::string name;
    // 0..1, сверху вниз (как PNG: y - верхняя кромка спрайта); с half-texel inset,
    // если атлас пёкся с `inset true`.
    Math::Rect  uvRect { 0.0f, 0.0f, 1.0f, 1.0f };
    uint32_t    width  = 0;              // пикселей атласа
    uint32_t    height = 0;
    Math::Vec2  pivot  { 0.5f, 0.5f };   // 0..1, y вверх (0.5 0.0 - низ по центру)
};

} // namespace Fire2D::IO
