#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Graphics/Mesh.h"
#include "Fire2D/Graphics/Vertex.h"
#include "Fire2D/Math/Rect.h"
#include "Fire2D/Math/Vec3.h"
#include <memory>

namespace Fire2D::Graphics::Primitives {
using namespace Math;

// Фабрики стандартных примитивов. Все возвращают Mesh с единым layout =
// StandardVertexLayout() (Vec3 pos + Vec2 uv + Color), совместимым со ВСЕМИ
// built-in шейдерами (Sprite/Line/Standard3D) и кастом-шейдерами с
// `float3 a_Pos : POSITION`. 2D-примитивы кладут z=0. Y-вверх.
//
// LINEAR-ПАЙПЛАЙН: цвета вершин пишутся СЫРЫМИ (НЕ через ColorPipeline::
// ToRender) - это low-level raw-mesh путь (см. CLAUDE.md "low-level raw mesh
// UV"). Если строишь цветной mesh под linear-пайплайн - линеаризуй цвет сам
// через Fire2D::SrgbToLinear перед передачей сюда.

// Треугольник с отдельным цветом в каждой вершине (z=0).
FIRE2D_EXPORT std::unique_ptr<Mesh> Triangle(
    Vec2 p0, Fire2D::Color c0,
    Vec2 p1, Fire2D::Color c1,
    Vec2 p2, Fire2D::Color c2);

// Прямоугольник, заполненный сплошным цветом (z=0). Единый Quad для любого
// vec3-шейдера (built-in + fullscreen-NDC present/post/mask + custom).
FIRE2D_EXPORT std::unique_ptr<Mesh> Quad(
    const Rect& rect, Fire2D::Color color = Fire2D::Color::White());

// 3D-куб: 24 уникальных вершины (4 per face, 6 faces) + 36 indices. Pre-baked
// face-direction тинт (top ярче, bottom темнее, sides medium) - unlit-with-bake
// освещение, кубы читаемы и без shader-light'а. Для GPU instancing
// (Graphics::DrawMeshInstanced) и любой 3D-геометрии.
FIRE2D_EXPORT std::shared_ptr<Mesh> Cube(
    Vec3 halfSize = { 0.5f, 0.5f, 0.5f },
    Fire2D::Color color = Fire2D::Color::White());

} // namespace Fire2D::Graphics::Primitives
