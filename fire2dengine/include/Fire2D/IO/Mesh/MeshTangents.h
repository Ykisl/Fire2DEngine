#pragma once

#include "Fire2D/Graphics/VertexLit.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Math/Vec3.h"
#include "Fire2D/Math/Vec4.h"

#include <cstdint>
#include <span>

// Тангенты для карт нормалей в базисе MikkTSpace (M. Mikkelsen, 2008) - в нём пекут
// Blender, Substance, xNormal, Unity ("Calculate Mikktspace"), его требует glTF: карта,
// запечённая там, ложится без швов и перекосов. Своя реализация того же алгоритма
// (сверяется с тангентами Blender в EngineTests).
//
// Тангент - float4: xyz - направление роста U по поверхности, w - знак битангента:
// B = cross(N, T) * w указывает "вверх" по картинке (+Y карты нормалей, соглашение
// OpenGL / glTF / Blender). UV на входе - как во всём движке, сверху вниз.
//
// Код - src/IO/Mesh/MeshTangents.cpp; собирается в движок и в Fire2DMeshc.

namespace Fire2D::IO {

// По треугольникам подряд (3 угла на треугольник; все массивы - по углу): тангент на угол.
// Fire2DMeshc зовёт до сварки вершин - угол со своим тангентом становится своей вершиной
// (швы развёртки, зеркальные половины).
void ComputeMikkTangents(std::span<const Math::Vec3> positions, std::span<const Math::Vec3> normals,
                         std::span<const Math::Vec2> uvs, std::span<Math::Vec4> tangents);

// Тангенты вершин индексного меша (Unity Mesh.RecalculateTangents): MikkTSpace по углам,
// среднее по вершине, ортогонально нормали. Вершины уже разделены по UV - для
// процедурных мешей и примитивов этого достаточно; модели считает Fire2DMeshc по углам.
void RecalculateTangents(std::span<Graphics::VertexLit> vertices, std::span<const uint32_t> indices);

} // namespace Fire2D::IO
