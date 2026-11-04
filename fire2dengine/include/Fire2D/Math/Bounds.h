#pragma once

#include "Fire2D/Math/Mat4.h"
#include "Fire2D/Math/Vec3.h"

#include <algorithm>
#include <cmath>

namespace Fire2D::Math {

// Осевой 3D-бокс (AABB), Unity Bounds: центр + половина размера.
//
//   Bounds b = Bounds::FromMinMax({ -1, 0, -1 }, { 1, 2, 1 });
//   b.Encapsulate(point);
//   Bounds world = b.Transformed(modelMatrix);   // AABB повёрнутого бокса
struct Bounds {
    Vec3 center  = { 0.0f, 0.0f, 0.0f };
    Vec3 extents = { 0.0f, 0.0f, 0.0f };   // половина размера, >= 0

    constexpr Bounds() = default;
    constexpr Bounds(Vec3 c, Vec3 size) : center(c), extents(size * 0.5f) {}

    static constexpr Bounds FromMinMax(Vec3 mn, Vec3 mx) {
        Bounds b;
        b.center  = (mn + mx) * 0.5f;
        b.extents = (mx - mn) * 0.5f;
        return b;
    }

    constexpr Vec3 Min()  const { return center - extents; }
    constexpr Vec3 Max()  const { return center + extents; }
    constexpr Vec3 Size() const { return extents * 2.0f; }

    void SetMinMax(Vec3 mn, Vec3 mx) { *this = FromMinMax(mn, mx); }

    void Encapsulate(Vec3 p) {
        const Vec3 mn = Min(), mx = Max();
        SetMinMax({ std::min(mn.x, p.x), std::min(mn.y, p.y), std::min(mn.z, p.z) },
                  { std::max(mx.x, p.x), std::max(mx.y, p.y), std::max(mx.z, p.z) });
    }
    void Encapsulate(const Bounds& b) { Encapsulate(b.Min()); Encapsulate(b.Max()); }

    void Expand(float amount) { extents += Vec3{ amount, amount, amount } * 0.5f; }

    constexpr bool Contains(Vec3 p) const {
        const Vec3 mn = Min(), mx = Max();
        return p.x >= mn.x && p.x <= mx.x && p.y >= mn.y && p.y <= mx.y &&
               p.z >= mn.z && p.z <= mx.z;
    }
    constexpr bool Intersects(const Bounds& o) const {
        const Vec3 a0 = Min(), a1 = Max(), b0 = o.Min(), b1 = o.Max();
        return a0.x <= b1.x && a1.x >= b0.x && a0.y <= b1.y && a1.y >= b0.y &&
               a0.z <= b1.z && a1.z >= b0.z;
    }

    // AABB бокса после аффинного преобразования m (Arvo: центр - как точка,
    // экстенты - через |m3x3|). Точный для поворота/масштаба/сдвига.
    Bounds Transformed(const Mat4& m) const {
        Bounds r;
        r.center = m.TransformPoint(center);
        const Vec3 e = extents;
        r.extents = {
            std::fabs(m(0, 0)) * e.x + std::fabs(m(1, 0)) * e.y + std::fabs(m(2, 0)) * e.z,
            std::fabs(m(0, 1)) * e.x + std::fabs(m(1, 1)) * e.y + std::fabs(m(2, 1)) * e.z,
            std::fabs(m(0, 2)) * e.x + std::fabs(m(1, 2)) * e.y + std::fabs(m(2, 2)) * e.z,
        };
        return r;
    }

    constexpr bool operator==(const Bounds& o) const {
        return center == o.center && extents == o.extents;
    }
};

} // namespace Fire2D::Math
