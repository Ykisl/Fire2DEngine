#pragma once

#include "Fire2D/Physics/Collider.h"

#include <cmath>

namespace Fire2D {
using namespace Math;

class FIRE2D_EXPORT CircleCollider : public Collider {
public:
    float radius = 0.5f;

    CircleCollider() = default;
    explicit CircleCollider(float r) : radius(r) {}

    // Радиус с учётом мирового масштаба объекта (берём наибольший по осям -
    // для симметричного круга использовать неравный scale не очень осмысленно).
    float EffectiveRadius() const {
        const Vec2 s = gameObject->transform.scale();
        const float sx = s.x < 0 ? -s.x : s.x;
        const float sy = s.y < 0 ? -s.y : s.y;
        return radius * (sx > sy ? sx : sy);
    }

    Rect GetBounds() const override {
        const Vec2  c = WorldCenter();
        const float r = EffectiveRadius();
        return { c.x - r, c.y - r, r*2.0f, r*2.0f };
    }
};

} // namespace Fire2D
