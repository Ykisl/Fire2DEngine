#pragma once

#include "Fire2D/Math/Bounds.h"
#include "Fire2D/Math/Mat4.h"
#include "Fire2D/Math/Plane.h"
#include "Fire2D/Math/Vec3.h"

#include <array>
#include <cmath>

namespace Fire2D::Math {

// Пирамида видимости камеры: шесть плоскостей с нормалями ВНУТРЬ
// (Unity GeometryUtility.CalculateFrustumPlanes). Строится из ViewProjection
// любой проекции - ortho, perspective, кастомной (oblique-зеркало).
//
//   const Frustum f = camera->ViewFrustum();
//   if (!f.Intersects(renderer->WorldBounds())) { /* не рисовать */ }
//
// Intersects(Bounds) консервативный: бокс вне пирамиды, но рядом с её ребром,
// может считаться видимым (лишний draw), а видимый бокс невидимым - никогда.
struct Frustum {
    static constexpr int kLeft = 0, kRight = 1, kBottom = 2, kTop = 3, kNear = 4, kFar = 5;

    std::array<Plane, 6> planes{};

    // Плоскости из clip = viewProj * world (Gribb-Hartmann). Внутри клипа
    // -w <= x,y <= w; глубина -w <= z <= w (GL) либо 0 <= z <= w (D3D/Vulkan/
    // Metal) - отсюда clipDepthZeroToOne, та же конвенция, что у проекции
    // (BaseCamera берёт её у backend'а). Нормали приведены к единичной длине:
    // SignedDistance - расстояние в мировых единицах.
    static Frustum FromMatrix(const Mat4& viewProj, bool clipDepthZeroToOne) {
        auto row = [&](int r) {
            return Plane{ { viewProj(0, r), viewProj(1, r), viewProj(2, r) }, viewProj(3, r) };
        };
        auto add = [](const Plane& a, const Plane& b, float sign) {
            return Plane{ a.normal + b.normal * sign, a.distance + b.distance * sign };
        };
        const Plane r0 = row(0), r1 = row(1), r2 = row(2), r3 = row(3);

        Frustum f;
        f.planes[kLeft]   = add(r3, r0,  1.0f);
        f.planes[kRight]  = add(r3, r0, -1.0f);
        f.planes[kBottom] = add(r3, r1,  1.0f);
        f.planes[kTop]    = add(r3, r1, -1.0f);
        f.planes[kNear]   = clipDepthZeroToOne ? r2 : add(r3, r2, 1.0f);
        f.planes[kFar]    = add(r3, r2, -1.0f);
        for (Plane& p : f.planes) p = p.Normalized();
        return f;
    }

    bool Contains(Vec3 p) const {
        for (const Plane& pl : planes)
            if (pl.SignedDistance(p) < 0.0f) return false;
        return true;
    }

    // Бокс отсекается, только если он целиком за одной из плоскостей: центр
    // дальше от плоскости, чем проекция половины размера на её нормаль.
    // NaN в bounds (сломанный transform) - сравнение ложно, бокс "видим":
    // лишний draw лучше пропавшего объекта.
    bool Intersects(const Bounds& b) const {
        for (const Plane& pl : planes) {
            const Vec3& n = pl.normal;
            const float r = std::fabs(n.x) * b.extents.x + std::fabs(n.y) * b.extents.y +
                            std::fabs(n.z) * b.extents.z;
            if (pl.SignedDistance(b.center) + r < 0.0f) return false;
        }
        return true;
    }
};

} // namespace Fire2D::Math
