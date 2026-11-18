#pragma once

#include "Fire2D/Math/Vec3.h"

#include <cmath>

namespace Fire2D::Math {

// Плоскость Dot(normal, p) + distance = 0 (Unity Plane). Положительная сторона -
// куда смотрит normal. Для frustum'а normal смотрит ВНУТРЬ: точка видима, если
// SignedDistance >= 0 для всех шести плоскостей.
struct Plane {
    Vec3  normal   = { 0.0f, 1.0f, 0.0f };
    float distance = 0.0f;

    constexpr Plane() = default;
    constexpr Plane(Vec3 n, float d) : normal(n), distance(d) {}

    // Плоскость через точку с заданной нормалью (нормаль не обязана быть единичной,
    // SignedDistance тогда в единицах |normal|; Normalized() приводит к метрам).
    static constexpr Plane FromPointNormal(Vec3 point, Vec3 n) { return { n, -Dot(n, point) }; }

    constexpr float SignedDistance(Vec3 p) const { return Dot(normal, p) + distance; }

    // Нормаль единичной длины - SignedDistance становится расстоянием в мировых
    // единицах. Вырожденная плоскость (нулевая нормаль) остаётся как есть:
    // SignedDistance = distance для любой точки.
    Plane Normalized() const {
        const float len = std::sqrt(Dot(normal, normal));
        if (len <= 0.0f) return *this;
        return { normal / len, distance / len };
    }
};

} // namespace Fire2D::Math
