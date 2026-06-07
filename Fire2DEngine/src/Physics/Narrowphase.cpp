// Collision-detection primitives для PhysicsWorld:
// - Boolean overlap (для Overlap-запросов: CircleCircle/OBBOBB/CircleOBB/OBBRect)
// - Contact-возвращающие (для collision resolve)
// - OBB helper + projection
// - Dispatch TestContact(a, b, out)

#include "Fire2D/Physics/BoxCollider.h"
#include "Fire2D/Physics/CircleCollider.h"
#include "Fire2D/Physics/Collider.h"
#include "Physics/CollisionInternal.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace Fire2D::detail {
using namespace Math;

OBB MakeOBB(const BoxCollider* b) {
    OBB o;
    o.center   = b->WorldCenter();
    o.halfSize = b->WorldHalfSize();
    const float r = b->WorldRotation();
    const float c = std::cos(r), s = std::sin(r);
    o.axisX = { c,  s };
    o.axisY = { -s, c };
    return o;
}

void ProjectOBB(const OBB& b, Vec2 axis, float& outMin, float& outMax) {
    const float cp = b.center.x * axis.x + b.center.y * axis.y;
    const float r  = std::fabs(b.axisX.x * axis.x + b.axisX.y * axis.y) * b.halfSize.x
                   + std::fabs(b.axisY.x * axis.x + b.axisY.y * axis.y) * b.halfSize.y;
    outMin = cp - r;
    outMax = cp + r;
}

// --- Boolean overlap (used by Overlap-queries; не нужен Contact) ---

bool CircleCircle(Vec2 ca, float ra, Vec2 cb, float rb) {
    const float dx = ca.x - cb.x, dy = ca.y - cb.y;
    const float rs = ra + rb;
    return dx*dx + dy*dy <= rs*rs;
}

bool OBBOBB(const OBB& a, const OBB& b) {
    const Vec2 axes[4] = { a.axisX, a.axisY, b.axisX, b.axisY };
    for (const Vec2& ax : axes) {
        float aMin, aMax, bMin, bMax;
        ProjectOBB(a, ax, aMin, aMax);
        ProjectOBB(b, ax, bMin, bMax);
        if (aMax < bMin || bMax < aMin) return false;
    }
    return true;
}

bool CircleOBB(Vec2 cc, float cr, const OBB& b) {
    const Vec2 d{ cc.x - b.center.x, cc.y - b.center.y };
    const float lx = d.x * b.axisX.x + d.y * b.axisX.y;
    const float ly = d.x * b.axisY.x + d.y * b.axisY.y;
    float px = lx; if (px < -b.halfSize.x) px = -b.halfSize.x; else if (px > b.halfSize.x) px = b.halfSize.x;
    float py = ly; if (py < -b.halfSize.y) py = -b.halfSize.y; else if (py > b.halfSize.y) py = b.halfSize.y;
    const float dx = lx - px, dy = ly - py;
    return dx*dx + dy*dy <= cr*cr;
}

bool OBBRect(const OBB& b, Rect queryBox) {
    OBB q;
    q.center   = queryBox.Center();
    q.halfSize = { queryBox.width * 0.5f, queryBox.height * 0.5f };
    q.axisX    = { 1.0f, 0.0f };
    q.axisY    = { 0.0f, 1.0f };
    return OBBOBB(b, q);
}

// --- Contact-возвращающие версии (normal от a → b) ---

bool CircleCircleContact(Vec2 ca, float ra, Vec2 cb, float rb, Contact& out) {
    const Vec2  d{ cb.x - ca.x, cb.y - ca.y };
    const float dist2 = d.x * d.x + d.y * d.y;
    const float rs    = ra + rb;
    if (dist2 > rs * rs) return false;

    const float dist = std::sqrt(dist2);
    if (dist > 1e-6f) {
        out.normal = { d.x / dist, d.y / dist };
    } else {
        out.normal = { 0.0f, 1.0f };  // centers совпадают
    }
    out.penetration = rs - dist;
    out.point = { ca.x + out.normal.x * (ra - 0.5f * out.penetration),
                  ca.y + out.normal.y * (ra - 0.5f * out.penetration) };
    return true;
}

bool OBBOBBContact(const OBB& a, const OBB& b, Contact& out) {
    const Vec2 axes[4] = { a.axisX, a.axisY, b.axisX, b.axisY };
    float minOverlap = std::numeric_limits<float>::infinity();
    Vec2  minAxis    { 1.0f, 0.0f };

    for (const Vec2& ax : axes) {
        float aMin, aMax, bMin, bMax;
        ProjectOBB(a, ax, aMin, aMax);
        ProjectOBB(b, ax, bMin, bMax);
        const float overlap = std::min(aMax, bMax) - std::max(aMin, bMin);
        if (overlap <= 0.0f) return false;
        if (overlap < minOverlap) {
            minOverlap = overlap;
            minAxis    = ax;
        }
    }

    // Ensure normal points from a → b.
    const Vec2 ab{ b.center.x - a.center.x, b.center.y - a.center.y };
    const float d = ab.x * minAxis.x + ab.y * minAxis.y;
    if (d < 0.0f) { minAxis.x = -minAxis.x; minAxis.y = -minAxis.y; }

    out.normal      = minAxis;
    out.penetration = minOverlap;
    out.point = { 0.5f * (a.center.x + b.center.x), 0.5f * (a.center.y + b.center.y) };
    return true;
}

bool CircleOBBContact(Vec2 cc, float cr, const OBB& b, Contact& out, bool circleIsA) {
    const Vec2 d{ cc.x - b.center.x, cc.y - b.center.y };
    const float lx = d.x * b.axisX.x + d.y * b.axisX.y;
    const float ly = d.x * b.axisY.x + d.y * b.axisY.y;

    float px = lx; if (px < -b.halfSize.x) px = -b.halfSize.x; else if (px > b.halfSize.x) px = b.halfSize.x;
    float py = ly; if (py < -b.halfSize.y) py = -b.halfSize.y; else if (py > b.halfSize.y) py = b.halfSize.y;

    const float dx = lx - px, dy = ly - py;
    const float dist2 = dx * dx + dy * dy;
    if (dist2 > cr * cr) return false;

    Vec2  localNormal;
    float penetration;
    if (dist2 > 1e-12f) {
        const float dist = std::sqrt(dist2);
        localNormal = { dx / dist, dy / dist };
        penetration = cr - dist;
    } else {
        // Centre внутри box'а — выбираем ближайшую грань.
        const float dxOver = b.halfSize.x - std::fabs(lx);
        const float dyOver = b.halfSize.y - std::fabs(ly);
        if (dxOver < dyOver) {
            localNormal = { lx > 0 ? 1.0f : -1.0f, 0.0f };
            penetration = cr + dxOver;
        } else {
            localNormal = { 0.0f, ly > 0 ? 1.0f : -1.0f };
            penetration = cr + dyOver;
        }
    }

    Vec2 worldNormal{ localNormal.x * b.axisX.x + localNormal.y * b.axisY.x,
                      localNormal.x * b.axisX.y + localNormal.y * b.axisY.y };

    // Convention: normal от a → b. local-normal указывает box → circle.
    // Если circle = a, нужна circle → box → invertируем.
    if (circleIsA) { worldNormal.x = -worldNormal.x; worldNormal.y = -worldNormal.y; }

    out.normal      = worldNormal;
    out.penetration = penetration;
    out.point       = { cc.x - worldNormal.x * (circleIsA ? cr : -cr),
                        cc.y - worldNormal.y * (circleIsA ? cr : -cr) };
    return true;
}

bool TestContact(Collider* a, Collider* b, Contact& out) {
    auto* ca = dynamic_cast<CircleCollider*>(a);
    auto* cb = dynamic_cast<CircleCollider*>(b);
    auto* ba = dynamic_cast<BoxCollider*>(a);
    auto* bb = dynamic_cast<BoxCollider*>(b);
    out.a = a; out.b = b;
    if (ca && cb) return CircleCircleContact(ca->WorldCenter(), ca->EffectiveRadius(),
                                              cb->WorldCenter(), cb->EffectiveRadius(), out);
    if (ba && bb) return OBBOBBContact(MakeOBB(ba), MakeOBB(bb), out);
    if (ca && bb) return CircleOBBContact(ca->WorldCenter(), ca->EffectiveRadius(),
                                           MakeOBB(bb), out, /*circleIsA=*/true);
    if (ba && cb) return CircleOBBContact(cb->WorldCenter(), cb->EffectiveRadius(),
                                           MakeOBB(ba), out, /*circleIsA=*/false);
    return false;
}

// --- Raycast primitives ---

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
