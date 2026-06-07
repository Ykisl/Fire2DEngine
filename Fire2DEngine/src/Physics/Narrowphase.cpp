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

int CircleCircleContact(Vec2 ca, float ra, Vec2 cb, float rb,
                          Contact out[kMaxContactsPerPair])
{
    const Vec2  d{ cb.x - ca.x, cb.y - ca.y };
    const float dist2 = d.x * d.x + d.y * d.y;
    const float rs    = ra + rb;
    if (dist2 > rs * rs) return 0;

    const float dist = std::sqrt(dist2);
    if (dist > 1e-6f) {
        out[0].normal = { d.x / dist, d.y / dist };
    } else {
        out[0].normal = { 0.0f, 1.0f };
    }
    out[0].penetration = rs - dist;
    out[0].point = { ca.x + out[0].normal.x * (ra - 0.5f * out[0].penetration),
                     ca.y + out[0].normal.y * (ra - 0.5f * out[0].penetration) };
    return 1;
}

// Closest point на OBB к point query (world space).
Vec2 ClosestPointOnOBB(const OBB& b, Vec2 p) {
    const Vec2 d{ p.x - b.center.x, p.y - b.center.y };
    float lx = d.x * b.axisX.x + d.y * b.axisX.y;
    float ly = d.x * b.axisY.x + d.y * b.axisY.y;
    if (lx < -b.halfSize.x) lx = -b.halfSize.x; else if (lx > b.halfSize.x) lx = b.halfSize.x;
    if (ly < -b.halfSize.y) ly = -b.halfSize.y; else if (ly > b.halfSize.y) ly = b.halfSize.y;
    return { b.center.x + lx * b.axisX.x + ly * b.axisY.x,
             b.center.y + lx * b.axisX.y + ly * b.axisY.y };
}

// --- OBB-OBB manifold через reference/incident face + Sutherland-Hodgman ---
//
// 4 вершины OBB (углы): bl, br, tr, tl.
inline void OBBVertices(const OBB& b, Vec2 v[4]) {
    const Vec2 hx{ b.axisX.x * b.halfSize.x, b.axisX.y * b.halfSize.x };
    const Vec2 hy{ b.axisY.x * b.halfSize.y, b.axisY.y * b.halfSize.y };
    v[0] = { b.center.x - hx.x - hy.x, b.center.y - hx.y - hy.y }; // bl
    v[1] = { b.center.x + hx.x - hy.x, b.center.y + hx.y - hy.y }; // br
    v[2] = { b.center.x + hx.x + hy.x, b.center.y + hx.y + hy.y }; // tr
    v[3] = { b.center.x - hx.x + hy.x, b.center.y - hx.y + hy.y }; // tl
}

// Reference edge на box `b` — edge чья outward normal ближе всего к `n`.
inline void FindReferenceEdge(const OBB& b, Vec2 n,
                              Vec2& outV0, Vec2& outV1, Vec2& outNormal)
{
    Vec2 v[4]; OBBVertices(b, v);
    const Vec2 normals[4] = {
        {  b.axisY.x,  b.axisY.y }, // top: edge tl→tr
        { -b.axisY.x, -b.axisY.y }, // bot: edge bl→br
        {  b.axisX.x,  b.axisX.y }, // right: edge br→tr
        { -b.axisX.x, -b.axisX.y }, // left: edge bl→tl
    };
    const int edgeIdx[4][2] = { {3,2}, {0,1}, {1,2}, {0,3} };
    int best = 0;
    float bestDot = normals[0].x * n.x + normals[0].y * n.y;
    for (int i = 1; i < 4; ++i) {
        const float d = normals[i].x * n.x + normals[i].y * n.y;
        if (d > bestDot) { bestDot = d; best = i; }
    }
    outV0 = v[edgeIdx[best][0]];
    outV1 = v[edgeIdx[best][1]];
    outNormal = normals[best];
}

// Incident edge на box `b` — edge с outward normal максимально против `n`
// (т.е. dot минимален).
inline void FindIncidentEdge(const OBB& b, Vec2 n, Vec2& outV0, Vec2& outV1) {
    Vec2 v[4]; OBBVertices(b, v);
    const Vec2 normals[4] = {
        {  b.axisY.x,  b.axisY.y },
        { -b.axisY.x, -b.axisY.y },
        {  b.axisX.x,  b.axisX.y },
        { -b.axisX.x, -b.axisX.y },
    };
    const int edgeIdx[4][2] = { {3,2}, {0,1}, {1,2}, {0,3} };
    int best = 0;
    float bestDot = normals[0].x * n.x + normals[0].y * n.y;
    for (int i = 1; i < 4; ++i) {
        const float d = normals[i].x * n.x + normals[i].y * n.y;
        if (d < bestDot) { bestDot = d; best = i; }
    }
    outV0 = v[edgeIdx[best][0]];
    outV1 = v[edgeIdx[best][1]];
}

// Clip segment [v0..v1] keep points where (v · axis) >= offset.
// Возвращает 0..2 точек.
inline int ClipSegmentToHalfspace(Vec2 v0, Vec2 v1, Vec2 axis, float offset,
                                    Vec2 out[2])
{
    int n = 0;
    const float d0 = v0.x * axis.x + v0.y * axis.y - offset;
    const float d1 = v1.x * axis.x + v1.y * axis.y - offset;
    if (d0 >= 0.0f) out[n++] = v0;
    if (d1 >= 0.0f) out[n++] = v1;
    if (d0 * d1 < 0.0f && n < 2) {
        const float t = d0 / (d0 - d1);
        out[n++] = { v0.x + (v1.x - v0.x) * t, v0.y + (v1.y - v0.y) * t };
    }
    return std::min(n, 2);
}

int OBBOBBContact(const OBB& a, const OBB& b, Contact out[kMaxContactsPerPair]) {
    const Vec2 axes[4] = { a.axisX, a.axisY, b.axisX, b.axisY };
    float minOverlap = std::numeric_limits<float>::infinity();
    int   minIdx     = 0;

    for (int i = 0; i < 4; ++i) {
        float aMin, aMax, bMin, bMax;
        ProjectOBB(a, axes[i], aMin, aMax);
        ProjectOBB(b, axes[i], bMin, bMax);
        const float overlap = std::min(aMax, bMax) - std::max(aMin, bMin);
        if (overlap <= 0.0f) return 0;
        if (overlap < minOverlap) {
            minOverlap = overlap;
            minIdx     = i;
        }
    }

    Vec2 n = axes[minIdx];
    const Vec2 ab{ b.center.x - a.center.x, b.center.y - a.center.y };
    if (ab.x * n.x + ab.y * n.y < 0.0f) { n.x = -n.x; n.y = -n.y; }

    // Reference box: тот чья ось дала min overlap. Reference face — face
    // с наружной нормалью совпадающей с n (push direction).
    const bool refIsA = (minIdx < 2);
    const OBB& refBox = refIsA ? a : b;
    const OBB& incBox = refIsA ? b : a;
    const Vec2 refN   = refIsA ? n : Vec2{ -n.x, -n.y };

    Vec2 refV0, refV1, refNormal;
    FindReferenceEdge(refBox, refN, refV0, refV1, refNormal);

    Vec2 incV0, incV1;
    FindIncidentEdge(incBox, refN, incV0, incV1);

    // Tangent reference edge — для двух side-plane clip'ов.
    Vec2 refTan{ refV1.x - refV0.x, refV1.y - refV0.y };
    const float refLen = std::sqrt(refTan.x * refTan.x + refTan.y * refTan.y);
    if (refLen < 1e-8f) {
        // Degenerate — fallback на center-avg single-point.
        const Vec2 pA = ClosestPointOnOBB(a, b.center);
        const Vec2 pB = ClosestPointOnOBB(b, a.center);
        out[0].normal      = n;
        out[0].penetration = minOverlap;
        out[0].point       = { (pA.x + pB.x) * 0.5f, (pA.y + pB.y) * 0.5f };
        return 1;
    }
    refTan.x /= refLen; refTan.y /= refLen;
    const float side0 = refV0.x * refTan.x + refV0.y * refTan.y;
    const float side1 = refV1.x * refTan.x + refV1.y * refTan.y;

    // Clip incident против левой и правой side-planes.
    Vec2 clipped[2];
    int cnt = ClipSegmentToHalfspace(incV0, incV1, refTan, side0, clipped);
    if (cnt < 1) return 0;
    Vec2 a0 = clipped[0], a1 = (cnt > 1) ? clipped[1] : clipped[0];

    Vec2 clipped2[2];
    cnt = ClipSegmentToHalfspace(a0, a1, { -refTan.x, -refTan.y }, -side1, clipped2);
    if (cnt < 1) return 0;

    // Оставляем только точки penetrating reference plane:
    //   sep = (p - refV0) · refNormal; sep <= 0 → penetrating, depth = -sep.
    int nOut = 0;
    for (int i = 0; i < cnt && nOut < kMaxContactsPerPair; ++i) {
        const Vec2 p = clipped2[i];
        const float sep = (p.x - refV0.x) * refNormal.x
                        + (p.y - refV0.y) * refNormal.y;
        if (sep > 0.0f) continue;
        out[nOut].normal      = n;
        out[nOut].penetration = -sep;
        out[nOut].point       = p;
        ++nOut;
    }
    if (nOut == 0) {
        // Все clipped over reference plane — fallback single-point.
        const Vec2 pA = ClosestPointOnOBB(a, b.center);
        const Vec2 pB = ClosestPointOnOBB(b, a.center);
        out[0].normal      = n;
        out[0].penetration = minOverlap;
        out[0].point       = { (pA.x + pB.x) * 0.5f, (pA.y + pB.y) * 0.5f };
        return 1;
    }
    return nOut;
}

int CircleOBBContact(Vec2 cc, float cr, const OBB& b,
                       Contact out[kMaxContactsPerPair], bool circleIsA)
{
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

    out[0].normal      = worldNormal;
    out[0].penetration = penetration;
    out[0].point       = { cc.x - worldNormal.x * (circleIsA ? cr : -cr),
                           cc.y - worldNormal.y * (circleIsA ? cr : -cr) };
    return 1;
}

int TestContact(Collider* a, Collider* b, Contact out[kMaxContactsPerPair]) {
    auto* ca = dynamic_cast<CircleCollider*>(a);
    auto* cb = dynamic_cast<CircleCollider*>(b);
    auto* ba = dynamic_cast<BoxCollider*>(a);
    auto* bb = dynamic_cast<BoxCollider*>(b);
    int n = 0;
    if      (ca && cb) n = CircleCircleContact(ca->WorldCenter(), ca->EffectiveRadius(),
                                                cb->WorldCenter(), cb->EffectiveRadius(), out);
    else if (ba && bb) n = OBBOBBContact(MakeOBB(ba), MakeOBB(bb), out);
    else if (ca && bb) n = CircleOBBContact(ca->WorldCenter(), ca->EffectiveRadius(),
                                             MakeOBB(bb), out, /*circleIsA=*/true);
    else if (ba && cb) n = CircleOBBContact(cb->WorldCenter(), cb->EffectiveRadius(),
                                             MakeOBB(ba), out, /*circleIsA=*/false);
    for (int i = 0; i < n; ++i) { out[i].a = a; out[i].b = b; }
    return n;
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
