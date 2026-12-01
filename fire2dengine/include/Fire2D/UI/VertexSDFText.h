#pragma once

#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Graphics/VertexLayout.h"
#include "Fire2D/Math/Vec2.h"

namespace Fire2D::UI {

// Вершина SDF-текста: Vec2 pos + uv + color + `weight` (для bold). ОТЛИЧАЕТСЯ
// от стандартного Graphics::Vertex (тот Vec3 pos) - SDF_Text.shader намеренно
// остаётся float2 a_Pos, поэтому это отдельный вершинный тип. НЕ расширять
// position до Vec3 без правки SDF_Text.shader (иначе тихий mismatch на GPU).
//   weight = 0    - нормальная толщина (порог 0.5 в шейдере)
//   weight = +X   - bold (порог 0.5 - X → больше пикселей считаются "внутри",
//                  глиф толще)
//   weight = -X   - light (порог 0.5 + X → глиф тоньше)
struct VertexSDFText {
    Math::Vec2 position;
    Math::Vec2 uv     = { 0.0f, 0.0f };
    Color      color  = Color::White();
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

} // namespace Fire2D::UI
