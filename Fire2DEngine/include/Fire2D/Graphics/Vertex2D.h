#pragma once

#include "Fire2D/Graphics/VertexLayout.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Math/Vec4.h"

namespace Fire2D::Graphics {
using namespace Math;

// Стандартная вершина 2D-движка: позиция, UV, цвет. Используется всеми
// встроенными примитивами, спрайтами и sprite-batcher'ом. Если
// пользователь использует стандартный layout, его шейдеры должны иметь:
//   layout(location = 0) in vec2 a_Pos;
//   layout(location = 1) in vec2 a_UV;
//   layout(location = 2) in vec4 a_Color;
struct Vertex2D {
    Vec2 position;
    Vec2 uv    = { 0.0f, 0.0f };
    Vec4 color = { 1.0f, 1.0f, 1.0f, 1.0f };
};

inline RHI::VertexLayout StandardVertex2DLayout() {
    return VertexLayoutOf<Vertex2D>()
        .Attr(0, &Vertex2D::position)
        .Attr(1, &Vertex2D::uv)
        .Attr(2, &Vertex2D::color)
        .Build();
}

} // namespace Fire2D::Graphics
