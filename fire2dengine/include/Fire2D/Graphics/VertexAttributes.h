#pragma once

#include <cstdint>

namespace Fire2D::Graphics {

// Где в вершине меша лежат атрибуты (смещения в байтах, -1 - атрибута нет).
// Позиция - float3, нормаль - float3, UV - float2, цвет - float4. Нужно тем,
// кто читает вершины не через input layout растрового шейдера: хит-шейдеры
// трассировки лучей (GetHitSurface), сборка BLAS.
//
// Mesh::Create / CreateIndexed заполняют сами по типу вершины
// (VertexAttributesOf<V>: Vertex, VertexLit); свой тип вершины - позиция в
// начале, остальное не известно (Mesh::SetVertexAttributes - описать).
struct VertexAttributes {
    uint32_t stride   = 0;
    int32_t  position = 0;
    int32_t  normal   = -1;
    int32_t  uv       = -1;
    int32_t  color    = -1;
};

template <class V>
struct VertexAttributesOf {
    static VertexAttributes Get() { return { uint32_t(sizeof(V)), 0, -1, -1, -1 }; }
};

} // namespace Fire2D::Graphics
