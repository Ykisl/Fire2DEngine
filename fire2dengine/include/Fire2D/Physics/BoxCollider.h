#pragma once

#include "Fire2D/Physics/Collider.h"

#include <cmath>

namespace Fire2D {
using namespace Math;

// BoxCollider - OBB (oriented bounding box). Учитывает transform.rotation()
// и transform.scale() объекта. Без поворота (rotation=0) ведёт себя как AABB.
//
// Narrowphase - SAT (separating-axis theorem) для Box-Box.
// Circle-OBB / Ray-OBB - через преобразование в локальную систему box'а.
class FIRE2D_EXPORT BoxCollider : public Collider {
public:
    Vec2 size = { 1.0f, 1.0f };

    BoxCollider() = default;
    explicit BoxCollider(Vec2 sz) : size(sz) {}

    // Полуразмер в мире (учитывая scale).
    Vec2 WorldHalfSize() const {
        const Vec2 s = gameObject->transform.scale();
        return { size.x * 0.5f * (s.x < 0 ? -s.x : s.x),
                 size.y * 0.5f * (s.y < 0 ? -s.y : s.y) };
    }

    // Поворот в радианах (Z-axis Euler).
    float WorldRotation() const {
        return gameObject->transform.Rotation2D();
    }

    // Охватывающий AABB - для broadphase. Для повёрнутого box'а это
    // прямоугольник, обёрнутый вокруг OBB по осям мира.
    Rect GetBounds() const override {
        const Vec2 c  = WorldCenter();
        const Vec2 hs = WorldHalfSize();
        const float r = WorldRotation();
        const float cr = std::fabs(std::cos(r));
        const float sr = std::fabs(std::sin(r));
        // ширина/высота охватывающего AABB:
        //   ex = |cos|*hx + |sin|*hy
        //   ey = |sin|*hx + |cos|*hy
        const float ex = cr * hs.x + sr * hs.y;
        const float ey = sr * hs.x + cr * hs.y;
        return { c.x - ex, c.y - ey, ex * 2.0f, ey * 2.0f };
    }
};

} // namespace Fire2D
