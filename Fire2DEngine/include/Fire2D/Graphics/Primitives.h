#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Mesh.h"
#include "Fire2D/Graphics/Vertex2D.h"
#include "Fire2D/Math/Rect.h"
#include <memory>

namespace Fire2D::Graphics::Primitives {
using namespace Math;

// Фабрики стандартных 2D-примитивов. Возвращают готовый Mesh с layout =
// StandardVertex2DLayout(). Все примитивы Y-вверх, цвета sRGB/линейные
// по усмотрению шейдера.

// Треугольник с отдельным цветом в каждой вершине.
FIRE2D_EXPORT std::unique_ptr<Mesh> Triangle(
    Vec2 p0, Vec4 c0,
    Vec2 p1, Vec4 c1,
    Vec2 p2, Vec4 c2);

// Прямоугольник, заполненный сплошным цветом.
FIRE2D_EXPORT std::unique_ptr<Mesh> Quad(
    const Rect& rect, Vec4 color = { 1.0f, 1.0f, 1.0f, 1.0f });

// Круг из `segments` треугольников, центр в `center`, радиус `radius`.
FIRE2D_EXPORT std::unique_ptr<Mesh> Circle(
    Vec2 center, float radius, int segments = 32,
    Vec4 color = { 1.0f, 1.0f, 1.0f, 1.0f });

} // namespace Fire2D::Graphics::Primitives
