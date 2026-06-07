#pragma once

#include "Fire2D/Graphics/VertexLayout.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Math/Vec4.h"

namespace Fire2D {

// Вершина SDF-текста: то же что Vertex2D + `weight` (для bold).
//   weight = 0    — нормальная толщина (порог 0.5 в шейдере)
//   weight = +X   — bold (порог 0.5 - X → больше пикселей считаются "внутри",
//                  глиф толще)
//   weight = -X   — light (порог 0.5 + X → глиф тоньше)
struct VertexSDFText {
    Math::Vec2 position;
    Math::Vec2 uv     = { 0.0f, 0.0f };
    Math::Vec4 color  = { 1.0f, 1.0f, 1.0f, 1.0f };
    float      weight = 0.0f;
};

inline RHI::VertexLayout VertexSDFTextLayout() {
    return Graphics::VertexLayoutOf<VertexSDFText>()
        .Attr(0, &VertexSDFText::position)
        .Attr(1, &VertexSDFText::uv)
        .Attr(2, &VertexSDFText::color)
        .Attr(3, &VertexSDFText::weight)
        .Build();
}

} // namespace Fire2D
