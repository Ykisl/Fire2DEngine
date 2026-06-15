#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Graphics/Mesh.h"
#include "Fire2D/Graphics/Vertex2D.h"
#include "Fire2D/Math/Rect.h"
#include "Fire2D/Math/Vec3.h"
#include <memory>

namespace Fire2D::Graphics::Primitives {
using namespace Math;

// Фабрики стандартных 2D-примитивов. Возвращают готовый Mesh с layout =
// StandardVertex2DLayout(). Все примитивы Y-вверх, цвета sRGB/линейные
// по усмотрению шейдера.
//
// LINEAR-ПАЙПЛАЙН: цвета вершин пишутся СЫРЫМИ (НЕ через Graphics::
// ColorPipeline::ToRender) - это low-level raw-mesh путь, отдельная конвенция
// (см. CLAUDE.md "low-level raw mesh UV"). Авто-линеаризация была бы неверна:
// цвет печётся ОДИН раз при построении меша и не отвечал бы на runtime-toggle
// (в отличие от per-frame батчей). Если строишь цветной mesh для смешивания с
// linear-пайплайном - линеаризуй цвет сам через Fire2D::SrgbToLinear ПЕРЕД
// передачей сюда. Engine-internal present-quad использует White (no-op).

// Треугольник с отдельным цветом в каждой вершине.
FIRE2D_EXPORT std::unique_ptr<Mesh> Triangle(
    Vec2 p0, Fire2D::Color c0,
    Vec2 p1, Fire2D::Color c1,
    Vec2 p2, Fire2D::Color c2);

// Прямоугольник, заполненный сплошным цветом.
FIRE2D_EXPORT std::unique_ptr<Mesh> Quad(
    const Rect& rect, Fire2D::Color color = Fire2D::Color::White());

// Круг из `segments` треугольников, центр в `center`, радиус `radius`.
FIRE2D_EXPORT std::unique_ptr<Mesh> Circle(
    Vec2 center, float radius, int segments = 32,
    Fire2D::Color color = Fire2D::Color::White());

// 3D-куб: 24 уникальных вершины (4 per face, 6 faces) + 36 indices. Layout =
// StandardVertex3DLayout (Vec3 pos + Vec2 uv + Color). Pre-baked face-direction
// тинт (top brightest, bottom darkest, sides medium) для unlit-with-bake
// освещения - кубы хорошо видно даже без shader-light'а. Phase 2 (instancing).
FIRE2D_EXPORT std::shared_ptr<Mesh> Cube3D(
    Vec3 halfSize = { 0.5f, 0.5f, 0.5f },
    Fire2D::Color color = Fire2D::Color::White());

} // namespace Fire2D::Graphics::Primitives
