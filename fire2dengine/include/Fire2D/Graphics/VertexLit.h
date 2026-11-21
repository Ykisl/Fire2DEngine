#pragma once

#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Graphics/VertexAttributes.h"
#include "Fire2D/Graphics/VertexLayout.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Math/Vec3.h"

#include <cstddef>

namespace Fire2D::Graphics {

// Вершина освещаемой 3D-геометрии: позиция, нормаль, UV, цвет (48 байт).
// Отдельный тип, а не нормаль в стандартном Vertex: спрайты/линии/UI нормаль
// не используют, а их батчи гоняют вершины каждый кадр (36 vs 48 байт).
//
// Используют: импортированные модели (.fmesh, Assets::LoadModel/LoadMesh),
// Primitives::LitCube/LitSphere/LitPlane, built-in SimpleLit.
//
// Шейдер объявляет входы в том же порядке:
//   float3 pos    : POSITION;
//   float3 normal : NORMAL;
//   float2 uv     : TEXCOORD0;
//   float4 color  : COLOR;
struct VertexLit {
    Math::Vec3 position;
    Math::Vec3 normal = { 0.0f, 1.0f, 0.0f };
    Math::Vec2 uv     = { 0.0f, 0.0f };
    Color      color  = Color::White();
};
static_assert(sizeof(VertexLit) == 48, "VertexLit must be 48 bytes (= IO::FmeshVertex, раскладка .fmesh)");

template <>
struct VertexAttributesOf<VertexLit> {
    static VertexAttributes Get() {
        return { uint32_t(sizeof(VertexLit)), int32_t(offsetof(VertexLit, position)),
                 int32_t(offsetof(VertexLit, normal)), int32_t(offsetof(VertexLit, uv)),
                 int32_t(offsetof(VertexLit, color)) };
    }
};

inline RHI::VertexLayout VertexLitLayout() {
    return VertexLayoutOf<VertexLit>()
        .Attr(0, &VertexLit::position)
        .Attr(1, &VertexLit::normal)
        .Attr(2, &VertexLit::uv)
        .Attr(3, &VertexLit::color)
        .Build();
}

} // namespace Fire2D::Graphics
