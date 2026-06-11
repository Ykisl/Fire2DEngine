// Raycast-primitives: ray vs circle/AABB + dispatch TestRay по типам
// коллайдеров (Circle/Box/Polygon). Используются Raycast*-queries.

#include "Fire2D/Physics/BoxCollider.h"
#include "Fire2D/Physics/CircleCollider.h"
#include "Fire2D/Physics/Collider.h"
#include "Fire2D/Physics/PolygonCollider.h"
#include "Physics/CollisionInternal.h"
#include "Physics/NarrowphaseInternal.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace Fire2D::detail {
using namespace Math;

float RayCircle(Vec2 origin, Vec2 dir, Vec2 c, float r) {
    const Vec2 oc{ origin.x - c.x, origin.y - c.y };
    const float b     = oc.x*dir.x + oc.y*dir.y;
    const float cterm = oc.x*oc.x + oc.y*oc.y - r*r;
    const float disc  = b*b - cterm;
    if (disc < 0.0f) return -1.0f;
    const float sd = std::sqrt(disc);
    float t = -b - sd;
    if (t < 0.0f) t = -b + sd;
    return t;
}

float RayAABB(Vec2 origin, Vec2 dir, Rect box) {
    float tmin = -std::numeric_limits<float>::infinity();
    float tmax =  std::numeric_limits<float>::infinity();
    const float o[2] = { origin.x, origin.y };
    const float d[2] = { dir.x,    dir.y };
    const float lo[2] = { box.Left(),   box.Bottom() };
    const float hi[2] = { box.Right(),  box.Top()    };

    for (int i = 0; i < 2; ++i) {
        if (std::fabs(d[i]) < 1e-8f) {
            if (o[i] < lo[i] || o[i] > hi[i]) return -1.0f;
        } else {
            const float inv = 1.0f / d[i];
            float t1 = (lo[i] - o[i]) * inv;
            float t2 = (hi[i] - o[i]) * inv;
            if (t1 > t2) std::swap(t1, t2);
            if (t1 > tmin) tmin = t1;
            if (t2 < tmax) tmax = t2;
            if (tmin > tmax) return -1.0f;
        }
    }
    return tmin >= 0.0f ? tmin : tmax;
}

bool TestRay(Collider* c, Vec2 origin, Vec2 dir, float maxT, RaycastHit& out) {
    float t = -1.0f;
    Vec2  normal{ 0, 0 };

    if (auto* cc = dynamic_cast<CircleCollider*>(c)) {
        t = RayCircle(origin, dir, cc->WorldCenter(), cc->EffectiveRadius());
        if (t < 0.0f || t > maxT) return false;
        const Vec2 p{ origin.x + dir.x*t, origin.y + dir.y*t };
        const Vec2 n{ p.x - cc->WorldCenter().x, p.y - cc->WorldCenter().y };
        const float nl = std::sqrt(n.x*n.x + n.y*n.y);
        normal = nl > 0 ? Vec2{ n.x/nl, n.y/nl } : Vec2{ 0, 1 };
    } else if (auto* bc = dynamic_cast<BoxCollider*>(c)) {
        const OBB obb = MakeOBB(bc);
        const Vec2 od{ origin.x - obb.center.x, origin.y - obb.center.y };
        const Vec2 localO{ od.x * obb.axisX.x + od.y * obb.axisX.y,
                            od.x * obb.axisY.x + od.y * obb.axisY.y };
        const Vec2 localD{ dir.x * obb.axisX.x + dir.y * obb.axisX.y,
                            dir.x * obb.axisY.x + dir.y * obb.axisY.y };
        const Rect localBox{ -obb.halfSize.x, -obb.halfSize.y,
                              obb.halfSize.x * 2.0f, obb.halfSize.y * 2.0f };
        t = RayAABB(localO, localD, localBox);
        if (t < 0.0f || t > maxT) return false;

        const Vec2 localP{ localO.x + localD.x * t, localO.y + localD.y * t };
        Vec2 localN;
        if (std::fabs(localP.x) / obb.halfSize.x > std::fabs(localP.y) / obb.halfSize.y)
            localN = { localP.x > 0 ? 1.0f : -1.0f, 0.0f };
        else
            localN = { 0.0f, localP.y > 0 ? 1.0f : -1.0f };
        normal = { localN.x * obb.axisX.x + localN.y * obb.axisY.x,
                   localN.x * obb.axisX.y + localN.y * obb.axisY.y };
    } else if (auto* pc = dynamic_cast<PolygonCollider*>(c)) {
        // Ray-vs-convex-polygon: проверяем segment intersection с каждой
        // edge, берём min positive t. Normal = outward edge normal.
        const auto wv = pc->WorldVertices();
        if (wv.size() < 3) return false;
        const int N = static_cast<int>(wv.size());
        float bestT = std::numeric_limits<float>::infinity();
        Vec2  bestN { 0, 1 };
        bool  hit   = false;
        for (int i = 0; i < N; ++i) {
            const Vec2 v0 = wv[i];
            const Vec2 v1 = wv[(i + 1) % N];
            // Ray P(t) = origin + t*dir. Edge Q(s) = v0 + s*(v1 - v0), s∈[0,1].
            // Solve: origin + t*dir = v0 + s*(v1 - v0)
            //   [dir.x  -(v1.x-v0.x)] [t]   [v0.x - origin.x]
            //   [dir.y  -(v1.y-v0.y)] [s] = [v0.y - origin.y]
            const Vec2 e{ v1.x - v0.x, v1.y - v0.y };
            const float det = dir.x * (-e.y) - dir.y * (-e.x);
            if (std::fabs(det) < 1e-8f) continue;  // parallel
            const float invDet = 1.0f / det;
            const float rx = v0.x - origin.x;
            const float ry = v0.y - origin.y;
            const float tt = (rx * (-e.y) - ry * (-e.x)) * invDet;
            const float s  = (dir.x * ry  - dir.y * rx) * invDet;
            if (tt < 0.0f || tt > maxT) continue;
            if (s < 0.0f || s > 1.0f) continue;
            if (tt < bestT) {
                bestT = tt;
                bestN = EdgeNormalCCW(v0, v1);
                hit   = true;
            }
        }
        if (!hit) return false;
        t = bestT;
        normal = bestN;
    } else {
        return false;
    }

    out.collider   = c;
    out.gameObject = c->gameObject;
    out.distance   = t;
    out.point      = { origin.x + dir.x*t, origin.y + dir.y*t };
    out.normal     = normal;
    return true;
}

bool NormalizeDir(Vec2 in, Vec2& out) {
    const float l = std::sqrt(in.x*in.x + in.y*in.y);
    if (l < 1e-8f) return false;
    out = { in.x / l, in.y / l };
    return true;
}

} // namespace Fire2D::detail
