#pragma once

#include "Fire2D/Physics/Collider.h"

#include <cmath>

namespace Fire2D {
using namespace Math;

// CapsuleCollider - вертикальная "таблетка": prямоугольник body высотой
// 2*(halfHeight - radius) с двумя полукругами radius'а сверху и снизу.
// Total height = 2*halfHeight, total width = 2*radius.
//
// Используется в основном для platformer'ного KinematicBody2D - решает
// classic "AABB catches on tile corner" проблему: скруглённые концы
// soft-slide'ят по уступам и склонам.
//
// **Конвенция:** halfHeight включает caps (matches BoxCollider::size где
// size.y - полная высота). bodyLength = 2*(halfHeight - radius). Если
// halfHeight <= radius - capsule ведёт себя как capsule с halfHeight ==
// radius, т.е. круг радиуса radius (Unity semantics: height меньше
// диаметра клампится).
//
// **v1 ограничения:**
//   - Только vertical orientation (axis-aligned, нет horizontal capsule)
//   - Не учитывает transform.rotation() для shape orientation (capsule
//     остаётся вертикальной даже при повороте объекта)
//
// Kinematic движение: PhysicsWorld::SweepCapsule (TilemapCollider + обычные
// Box/Circle/Polygon) либо Tilemap::MoveCapsule (прямой tile-grid путь) -
// полная capsule-геометрия со скольжением по углам.
class FIRE2D_EXPORT CapsuleCollider : public Collider {
public:
    // Default: pill-shaped (bodyLength > diameter). 0.5 wide × 1.2 tall -
    // "Unity-like character capsule" пропорции. Game-code обычно override'ит
    // под конкретный sprite. Для круглого collider'а - используй CircleCollider.
    float radius     = 0.25f;  // half-width = pill radius
    float halfHeight = 0.6f;   // total half-height (включая caps)

    CapsuleCollider() = default;
    CapsuleCollider(float r, float hh) : radius(r), halfHeight(hh) {}

    // Effective radius в мире (с учётом scale.x). Берём абсолютное значение
    // (отрицательный scale = flip, для shape - то же самое).
    float WorldRadius() const {
        const Vec2 s = gameObject->transform.scale();
        const float sx = s.x < 0 ? -s.x : s.x;
        return radius * sx;
    }

    float WorldHalfHeight() const {
        const Vec2 s = gameObject->transform.scale();
        const float sy = s.y < 0 ? -s.y : s.y;
        return halfHeight * sy;
    }

    // bodyHalfLength = halfHeight - radius. Если <= 0, capsule = круг.
    float WorldBodyHalfLength() const {
        const float hh = WorldHalfHeight();
        const float r  = WorldRadius();
        const float bL = hh - r;
        return bL > 0.0f ? bL : 0.0f;
    }

    // World AABB - bounding box: 2*WorldRadius шириной, 2*WorldHalfHeight высотой.
    Rect GetBounds() const override {
        const Vec2  c  = WorldCenter();
        const float r  = WorldRadius();
        const float hh = WorldHalfHeight();
        return { c.x - r, c.y - hh, r * 2.0f, hh * 2.0f };
    }
};

} // namespace Fire2D
