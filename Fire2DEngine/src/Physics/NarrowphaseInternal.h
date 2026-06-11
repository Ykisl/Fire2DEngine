#pragma once

// Inline-helpers, шарящиеся между narrowphase-файлами
// (NarrowphaseCircle/Polygon/Dispatch + RayPrimitives). НЕ public API.

#include "Physics/CollisionInternal.h"

#include <cmath>

namespace Fire2D::detail {

// Outward normal CCW-polygon edge'а (v0 → v1) = perp_CW(edge), normalized.
inline Math::Vec2 EdgeNormalCCW(Math::Vec2 v0, Math::Vec2 v1) {
    const Math::Vec2 e{ v1.x - v0.x, v1.y - v0.y };
    const float len = std::sqrt(e.x * e.x + e.y * e.y);
    if (len < 1e-8f) return { 0, 1 };
    // CCW polygon → outward = perpendicular clockwise = (e.y, -e.x).
    return { e.y / len, -e.x / len };
}

// Проецирует polygon на ось, возвращает [min, max].
inline void ProjectPoly(const PolygonView& p, Math::Vec2 axis,
                        float& outMin, float& outMax) {
    outMin = outMax = p.verts[0].x * axis.x + p.verts[0].y * axis.y;
    for (int i = 1; i < p.count; ++i) {
        const float d = p.verts[i].x * axis.x + p.verts[i].y * axis.y;
        if (d < outMin) outMin = d;
        else if (d > outMax) outMax = d;
    }
}

// 4 вершины OBB в CCW порядке: bl, br, tr, tl. Используется и как
// OBB-as-polygon (dispatch), и для reference/incident edge поиска.
inline void OBBToVertices(const OBB& b, Math::Vec2 v[4]) {
    const Math::Vec2 hx{ b.axisX.x * b.halfSize.x, b.axisX.y * b.halfSize.x };
    const Math::Vec2 hy{ b.axisY.x * b.halfSize.y, b.axisY.y * b.halfSize.y };
    v[0] = { b.center.x - hx.x - hy.x, b.center.y - hx.y - hy.y }; // bl
    v[1] = { b.center.x + hx.x - hy.x, b.center.y + hx.y - hy.y }; // br
    v[2] = { b.center.x + hx.x + hy.x, b.center.y + hx.y + hy.y }; // tr
    v[3] = { b.center.x - hx.x + hy.x, b.center.y - hx.y + hy.y }; // tl
}

} // namespace Fire2D::detail
