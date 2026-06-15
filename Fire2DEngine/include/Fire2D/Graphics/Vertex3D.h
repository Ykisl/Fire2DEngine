#pragma once

#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Graphics/VertexLayout.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Math/Vec3.h"

namespace Fire2D::Graphics {
using namespace Math;

// Стандартная 3D-вершина движка: позиция Vec3, UV, цвет. Используется
// SpriteBatch / LineBatch и любой world-space геометрией в Unity-like
// 3D-backed пайплайне (Phase 1).
//
// Vertex2D остаётся для intrinsic 2D: UI Canvas, SDF text, PostBlitter
// (fullscreen NDC quad). См. CLAUDE.md "3D pipeline migration".
//
// Шейдер должен объявлять:
//   layout(location = 0) in vec3 a_Pos;
//   layout(location = 1) in vec2 a_UV;
//   layout(location = 2) in vec4 a_Color;
//
// Совместимость по байтам с прежним Vertex2D: атрибуты 1/2 имеют те же
// формат/семантику, отличается только размер атрибута 0 (Vec2 → Vec3).
struct Vertex3D {
    Vec3  position;
    Vec2  uv    = { 0.0f, 0.0f };
    Color color = Color::White();
};

inline RHI::VertexLayout StandardVertex3DLayout() {
    return VertexLayoutOf<Vertex3D>()
        .Attr(0, &Vertex3D::position)
        .Attr(1, &Vertex3D::uv)
        .Attr(2, &Vertex3D::color)
        .Build();
}

} // namespace Fire2D::Graphics
