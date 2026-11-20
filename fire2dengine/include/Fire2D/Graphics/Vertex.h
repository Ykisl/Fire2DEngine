#pragma once

#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Graphics/VertexAttributes.h"
#include "Fire2D/Graphics/VertexLayout.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Math/Vec3.h"

#include <cstddef>

namespace Fire2D::Graphics {
using namespace Math;

// Единая стандартная вершина движка: позиция Vec3, UV, цвет (36 байт).
// Используется ВСЕМ: SpriteBatch / LineBatch / Primitives / world-mesh /
// fullscreen-NDC квады (present/post/mask - z=0). Один вершинный стандарт -
// нет путаницы vec2/vec3 (исключение: UI SDF-текст использует более широкий
// VertexSDFText с доп. атрибутом `weight`, см. UI/VertexSDFText.h).
//
// Шейдер должен объявлять:
//   layout(location = 0) in vec3 a_Pos;
//   layout(location = 1) in vec2 a_UV;
//   layout(location = 2) in vec4 a_Color;
struct Vertex {
    Vec3  position;
    Vec2  uv    = { 0.0f, 0.0f };
    Color color = Color::White();
};

template <>
struct VertexAttributesOf<Vertex> {
    static VertexAttributes Get() {
        return { uint32_t(sizeof(Vertex)), int32_t(offsetof(Vertex, position)), -1,
                 int32_t(offsetof(Vertex, uv)), int32_t(offsetof(Vertex, color)) };
    }
};

inline RHI::VertexLayout StandardVertexLayout() {
    return VertexLayoutOf<Vertex>()
        .Attr(0, &Vertex::position)
        .Attr(1, &Vertex::uv)
        .Attr(2, &Vertex::color)
        .Build();
}

} // namespace Fire2D::Graphics
