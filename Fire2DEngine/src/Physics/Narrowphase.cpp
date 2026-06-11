// Collision-detection primitives для PhysicsWorld:
// - Boolean overlap (для Overlap-запросов: CircleCircle/OBBOBB/CircleOBB/OBBRect)
// - Contact-возвращающие (для collision resolve)
// - OBB helper + projection
// - Dispatch TestContact(a, b, out)

#include "Fire2D/Physics/BoxCollider.h"
#include "Fire2D/Physics/CircleCollider.h"
#include "Fire2D/Physics/Collider.h"
#include "Fire2D/Physics/PolygonCollider.h"
#include "Physics/CollisionInternal.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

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

// =============================================================================
// Convex polygon vs convex polygon (SAT + Sutherland-Hodgman face clip)
// =============================================================================
//
// Vertices в `verts[]` predполагаются в CCW порядке. Outward normal каждого
// edge (i → i+1) = perp_CW(edge) = (edge.y, -edge.x), normalized.

namespace {

inline Vec2 EdgeNormalCCW(Vec2 v0, Vec2 v1) {
    const Vec2 e{ v1.x - v0.x, v1.y - v0.y };
    const float len = std::sqrt(e.x * e.x + e.y * e.y);
    if (len < 1e-8f) return { 0, 1 };
    // CCW polygon → outward = perpendicular clockwise = (e.y, -e.x).
    return { e.y / len, -e.x / len };
}

// Проецирует polygon на ось, возвращает [min, max].
void ProjectPoly(const PolygonView& p, Vec2 axis, float& outMin, float& outMax) {
    outMin = outMax = p.verts[0].x * axis.x + p.verts[0].y * axis.y;
    for (int i = 1; i < p.count; ++i) {
        const float d = p.verts[i].x * axis.x + p.verts[i].y * axis.y;
        if (d < outMin) outMin = d;
        else if (d > outMax) outMax = d;
    }
}

// Centroid (для определения направления normal a→b).
Vec2 PolyCentroid(const PolygonView& p) {
    Vec2 c{ 0, 0 };
    for (int i = 0; i < p.count; ++i) { c.x += p.verts[i].x; c.y += p.verts[i].y; }
    const float inv = 1.0f / static_cast<float>(p.count);
    return { c.x * inv, c.y * inv };
}

// Reference edge — edge с outward normal ближе всего к target n.
// Возвращает индексы v0, v1 и нормаль.
void FindReferenceEdgePoly(const PolygonView& p, Vec2 n,
                            Vec2& outV0, Vec2& outV1, Vec2& outNormal)
{
    int best = 0;
    Vec2 bestN = EdgeNormalCCW(p.verts[0], p.verts[1 % p.count]);
    float bestDot = bestN.x * n.x + bestN.y * n.y;
    for (int i = 1; i < p.count; ++i) {
        const Vec2 cn = EdgeNormalCCW(p.verts[i], p.verts[(i + 1) % p.count]);
        const float d = cn.x * n.x + cn.y * n.y;
        if (d > bestDot) { bestDot = d; best = i; bestN = cn; }
    }
    outV0 = p.verts[best];
    outV1 = p.verts[(best + 1) % p.count];
    outNormal = bestN;
}

// Incident edge — edge с outward normal максимально opposite target n.
void FindIncidentEdgePoly(const PolygonView& p, Vec2 n, Vec2& outV0, Vec2& outV1) {
    int best = 0;
    Vec2 bestN = EdgeNormalCCW(p.verts[0], p.verts[1 % p.count]);
    float bestDot = bestN.x * n.x + bestN.y * n.y;
    for (int i = 1; i < p.count; ++i) {
        const Vec2 cn = EdgeNormalCCW(p.verts[i], p.verts[(i + 1) % p.count]);
        const float d = cn.x * n.x + cn.y * n.y;
        if (d < bestDot) { bestDot = d; best = i; bestN = cn; }
    }
    outV0 = p.verts[best];
    outV1 = p.verts[(best + 1) % p.count];
}

} // namespace

int PolyPolyContact(const PolygonView& a, const PolygonView& b,
                     Contact out[kMaxContactsPerPair])
{
    if (a.count < 3 || b.count < 3) return 0;

    // SAT: проверяем все edge-normals A и B.
    float minOverlap = std::numeric_limits<float>::infinity();
    Vec2  minAxis    { 1, 0 };
    bool  axisFromA  = true;

    auto TestAxes = [&](const PolygonView& p, bool isA) -> bool {
        for (int i = 0; i < p.count; ++i) {
            const Vec2 n = EdgeNormalCCW(p.verts[i], p.verts[(i + 1) % p.count]);
            float aMin, aMax, bMin, bMax;
            ProjectPoly(a, n, aMin, aMax);
            ProjectPoly(b, n, bMin, bMax);
            const float overlap = std::min(aMax, bMax) - std::max(aMin, bMin);
            if (overlap <= 0.0f) return false;
            if (overlap < minOverlap) {
                minOverlap = overlap;
                minAxis    = n;
                axisFromA  = isA;
            }
        }
        return true;
    };
    if (!TestAxes(a, true))  return 0;
    if (!TestAxes(b, false)) return 0;

    // Normal a→b: направление от centroid(a) к centroid(b).
    const Vec2 ca = PolyCentroid(a);
    const Vec2 cb = PolyCentroid(b);
    Vec2 n = minAxis;
    if ((cb.x - ca.x) * n.x + (cb.y - ca.y) * n.y < 0.0f) {
        n.x = -n.x; n.y = -n.y;
    }

    const PolygonView& refPoly = axisFromA ? a : b;
    const PolygonView& incPoly = axisFromA ? b : a;
    const Vec2 refN = axisFromA ? n : Vec2{ -n.x, -n.y };

    Vec2 refV0, refV1, refNormal;
    FindReferenceEdgePoly(refPoly, refN, refV0, refV1, refNormal);
    Vec2 incV0, incV1;
    FindIncidentEdgePoly(incPoly, refN, incV0, incV1);

    Vec2 refTan{ refV1.x - refV0.x, refV1.y - refV0.y };
    const float refLen = std::sqrt(refTan.x * refTan.x + refTan.y * refTan.y);
    if (refLen < 1e-8f) {
        // Degenerate — single-point fallback.
        out[0].normal      = n;
        out[0].penetration = minOverlap;
        out[0].point       = { (ca.x + cb.x) * 0.5f, (ca.y + cb.y) * 0.5f };
        return 1;
    }
    refTan.x /= refLen; refTan.y /= refLen;
    const float side0 = refV0.x * refTan.x + refV0.y * refTan.y;
    const float side1 = refV1.x * refTan.x + refV1.y * refTan.y;

    Vec2 clipped[2];
    int cnt = ClipSegmentToHalfspace(incV0, incV1, refTan, side0, clipped);
    if (cnt < 1) return 0;
    Vec2 a0 = clipped[0], a1 = (cnt > 1) ? clipped[1] : clipped[0];
    Vec2 clipped2[2];
    cnt = ClipSegmentToHalfspace(a0, a1, { -refTan.x, -refTan.y }, -side1, clipped2);
    if (cnt < 1) return 0;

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
        out[0].normal      = n;
        out[0].penetration = minOverlap;
        out[0].point       = { (ca.x + cb.x) * 0.5f, (ca.y + cb.y) * 0.5f };
        return 1;
    }
    return nOut;
}

// =============================================================================
// Circle vs convex polygon
// =============================================================================
//
// Алгоритм: для каждой edge polygon'а находим closest point на edge к circle
// center, проверяем dist² <= r². Если внутри polygon'а — нужна особая
// обработка (нормаль = ближайшее edge-normal). Используем SAT-flavored
// подход: тест проекций на edge normals + axis circle-to-nearest-vertex.

int CirclePolyContact(Vec2 cc, float cr, const PolygonView& p,
                       Contact out[kMaxContactsPerPair], bool circleIsA)
{
    if (p.count < 3) return 0;

    // 1) Edge-normal axes: проверяем что circle не отделён от polygon вдоль
    //    любой outward-normal стороны polygon'а.
    float bestSep    = -std::numeric_limits<float>::infinity();
    Vec2  bestNormal { 0, 1 };
    int   bestEdge   = 0;
    for (int i = 0; i < p.count; ++i) {
        const Vec2 v0 = p.verts[i];
        const Vec2 v1 = p.verts[(i + 1) % p.count];
        const Vec2 n  = EdgeNormalCCW(v0, v1);
        // Project circle: max along +n = (cc · n) + cr; min = (cc · n) - cr.
        // Project polygon: min/max через все vertices.
        float pMin, pMax;
        ProjectPoly(p, n, pMin, pMax);
        const float cProj = cc.x * n.x + cc.y * n.y;
        // separation: насколько circle "сзади" polygon'а вдоль -n.
        // sep = (cProj - cr) - pMax. > 0 = separated.
        const float sep = (cProj - cr) - pMax;
        if (sep > 0.0f) return 0;
        if (sep > bestSep) {
            bestSep    = sep;
            bestNormal = n;
            bestEdge   = i;
        }
    }
    // bestSep <= 0 → пересекаются. Penetration вдоль best edge normal.

    // 2) Закрытая часть: определить closest feature (vertex или edge).
    //    Берём reference edge bestEdge, проецируем circle center на его линию.
    //    Если projection попадает в [v0..v1] — closest feature = edge.
    //    Иначе closest feature = ближайший vertex.
    const Vec2 v0 = p.verts[bestEdge];
    const Vec2 v1 = p.verts[(bestEdge + 1) % p.count];
    const Vec2 edge{ v1.x - v0.x, v1.y - v0.y };
    const float eLen2 = edge.x * edge.x + edge.y * edge.y;
    const float dot   = (cc.x - v0.x) * edge.x + (cc.y - v0.y) * edge.y;
    const float t     = eLen2 > 1e-12f ? dot / eLen2 : 0.0f;

    Vec2 closest;
    Vec2 normal;
    float penetration;

    if (t <= 0.0f) {
        // Region: vertex v0
        closest = v0;
        const Vec2 d{ cc.x - v0.x, cc.y - v0.y };
        const float dist2 = d.x * d.x + d.y * d.y;
        if (dist2 > cr * cr) return 0;
        const float dist = std::sqrt(dist2);
        if (dist > 1e-6f) normal = { d.x / dist, d.y / dist };
        else              normal = bestNormal;
        penetration = cr - dist;
    } else if (t >= 1.0f) {
        // Region: vertex v1
        closest = v1;
        const Vec2 d{ cc.x - v1.x, cc.y - v1.y };
        const float dist2 = d.x * d.x + d.y * d.y;
        if (dist2 > cr * cr) return 0;
        const float dist = std::sqrt(dist2);
        if (dist > 1e-6f) normal = { d.x / dist, d.y / dist };
        else              normal = bestNormal;
        penetration = cr - dist;
    } else {
        // Region: edge surface
        closest = { v0.x + edge.x * t, v0.y + edge.y * t };
        // Если circle center INSIDE polygon, bestSep было < -cr и normal
        // должен указывать наружу = bestNormal; penetration = cr + |bestSep|.
        // Если SNAPS на edge surface снаружи — penetration = cr - dist.
        const Vec2 d{ cc.x - closest.x, cc.y - closest.y };
        const float dist2 = d.x * d.x + d.y * d.y;
        if (dist2 > cr * cr) return 0;
        const float dist = std::sqrt(dist2);
        // bestNormal указывает наружу edge'а. Если cc внутри polygon'а —
        // d смотрит против bestNormal; иначе d ≈ bestNormal direction.
        const float dotN = (cc.x - closest.x) * bestNormal.x
                         + (cc.y - closest.y) * bestNormal.y;
        if (dotN >= 0.0f) {
            // Circle снаружи (или на границе) — normal вдоль d.
            if (dist > 1e-6f) normal = { d.x / dist, d.y / dist };
            else              normal = bestNormal;
            penetration = cr - dist;
        } else {
            // Circle center внутри polygon → выталкиваем вдоль bestNormal.
            normal = bestNormal;
            penetration = cr + dist;  // |bestSep| ≈ dist в this region
        }
    }

    // Convention: normal a→b. Сейчас normal указывает от polygon к circle.
    // Если circle == a → нужно от a (circle) к b (polygon) → invert.
    if (circleIsA) { normal.x = -normal.x; normal.y = -normal.y; }

    out[0].normal      = normal;
    out[0].penetration = penetration;
    // Contact point — на surface circle в направлении нормали к polygon.
    // (для circleIsA: -normal направлен от circle наружу к polygon)
    if (circleIsA) {
        out[0].point = { cc.x + normal.x * cr, cc.y + normal.y * cr };
    } else {
        out[0].point = { cc.x - normal.x * cr, cc.y - normal.y * cr };
    }
    return 1;
}

// =============================================================================
// Helpers для конвертации BoxCollider/PolygonCollider в PolygonView
// =============================================================================
//
// OBB-as-polygon: vertices в CCW порядке (bl, br, tr, tl). Используется для
// Box-Polygon (через poly-poly). Box-Box оставляем на специализированном
// OBBOBBContact (быстрее).

namespace {

void OBBToVertices(const OBB& b, Vec2 v[4]) {
    const Vec2 hx{ b.axisX.x * b.halfSize.x, b.axisX.y * b.halfSize.x };
    const Vec2 hy{ b.axisY.x * b.halfSize.y, b.axisY.y * b.halfSize.y };
    v[0] = { b.center.x - hx.x - hy.x, b.center.y - hx.y - hy.y };
    v[1] = { b.center.x + hx.x - hy.x, b.center.y + hx.y - hy.y };
    v[2] = { b.center.x + hx.x + hy.x, b.center.y + hx.y + hy.y };
    v[3] = { b.center.x - hx.x + hy.x, b.center.y - hx.y + hy.y };
}

} // namespace

int TestContact(Collider* a, Collider* b, Contact out[kMaxContactsPerPair]) {
    auto* ca = dynamic_cast<CircleCollider*>(a);
    auto* cb = dynamic_cast<CircleCollider*>(b);
    auto* ba = dynamic_cast<BoxCollider*>(a);
    auto* bb = dynamic_cast<BoxCollider*>(b);
    auto* pa = dynamic_cast<PolygonCollider*>(a);
    auto* pb = dynamic_cast<PolygonCollider*>(b);
    int n = 0;

    // Lazy world-vertices buffers (poly или OBB-as-poly).
    std::vector<Vec2> wvA, wvB;
    Vec2 obbA[4], obbB[4];
    PolygonView viewA{}, viewB{};
    auto FillA = [&]() {
        if (pa) { wvA = pa->WorldVertices(); viewA = { wvA.data(), (int)wvA.size() }; }
        else if (ba) { OBBToVertices(MakeOBB(ba), obbA); viewA = { obbA, 4 }; }
    };
    auto FillB = [&]() {
        if (pb) { wvB = pb->WorldVertices(); viewB = { wvB.data(), (int)wvB.size() }; }
        else if (bb) { OBBToVertices(MakeOBB(bb), obbB); viewB = { obbB, 4 }; }
    };

    if      (ca && cb) n = CircleCircleContact(ca->WorldCenter(), ca->EffectiveRadius(),
                                                cb->WorldCenter(), cb->EffectiveRadius(), out);
    // Box-Box — спец fast-path SAT для OBB (быстрее polygon).
    else if (ba && bb) n = OBBOBBContact(MakeOBB(ba), MakeOBB(bb), out);
    // Circle vs Box.
    else if (ca && bb) n = CircleOBBContact(ca->WorldCenter(), ca->EffectiveRadius(),
                                             MakeOBB(bb), out, /*circleIsA=*/true);
    else if (ba && cb) n = CircleOBBContact(cb->WorldCenter(), cb->EffectiveRadius(),
                                             MakeOBB(ba), out, /*circleIsA=*/false);
    // Circle vs Polygon.
    else if (ca && pb) { FillB(); n = CirclePolyContact(ca->WorldCenter(), ca->EffectiveRadius(),
                                                          viewB, out, /*circleIsA=*/true); }
    else if (pa && cb) { FillA(); n = CirclePolyContact(cb->WorldCenter(), cb->EffectiveRadius(),
                                                          viewA, out, /*circleIsA=*/false); }
    // Polygon vs Polygon (включая Polygon-Box через OBB-as-polygon).
    else if ((pa || ba) && (pb || bb)) {
        FillA(); FillB();
        n = PolyPolyContact(viewA, viewB, out);
    }

    for (int i = 0; i < n; ++i) { out[i].a = a; out[i].b = b; }
    return n;
}

int AABBVsColliderContact(Vec2 center, Vec2 halfSize, Collider* b,
                           Contact out[kMaxContactsPerPair])
{
    if (!b) return 0;

    // Синтезируем axis-aligned OBB вокруг AABB. axisX/Y — единичные world-оси.
    OBB ourOBB;
    ourOBB.center   = center;
    ourOBB.halfSize = halfSize;
    ourOBB.axisX    = { 1.0f, 0.0f };
    ourOBB.axisY    = { 0.0f, 1.0f };

    auto* cb = dynamic_cast<CircleCollider*>(b);
    auto* bb = dynamic_cast<BoxCollider*>(b);
    auto* pb = dynamic_cast<PolygonCollider*>(b);
    int n = 0;

    if (cb) {
        // CircleOBBContact: circleIsA=false → normal указывает OBB→Circle.
        // У нас OBB = "a" (наш AABB), Circle = "b" — это и нужно.
        n = CircleOBBContact(cb->WorldCenter(), cb->EffectiveRadius(),
                             ourOBB, out, /*circleIsA=*/false);
    } else if (bb) {
        n = OBBOBBContact(ourOBB, MakeOBB(bb), out);
    } else if (pb) {
        Vec2 obbVerts[4];
        OBBToVertices(ourOBB, obbVerts);
        PolygonView viewA{ obbVerts, 4 };
        std::vector<Vec2> wvB = pb->WorldVertices();
        PolygonView viewB{ wvB.data(), (int)wvB.size() };
        n = PolyPolyContact(viewA, viewB, out);
    }

    for (int i = 0; i < n; ++i) { out[i].a = nullptr; out[i].b = b; }
    return n;
}

int CapsuleVsColliderContact(Vec2 center, float radius, float halfHeight,
                              Collider* b,
                              Contact out[kMaxCapsuleContacts])
{
    if (!b) return 0;

    // Effective halfHeight (Unity semantics): капсула короче радиуса = круг.
    const float effHH     = (halfHeight > radius) ? halfHeight : radius;
    const float bodyHalfY = effHH - radius;

    auto* cb = dynamic_cast<CircleCollider*>(b);
    auto* bb = dynamic_cast<BoxCollider*>(b);
    auto* pb = dynamic_cast<PolygonCollider*>(b);
    if (!cb && !bb && !pb) return 0;

    int n = 0;

    // 1. Body OBB (axis-aligned), если есть вертикальная секция.
    if (bodyHalfY > 1e-6f) {
        OBB bodyOBB;
        bodyOBB.center   = center;
        bodyOBB.halfSize = { radius, bodyHalfY };
        bodyOBB.axisX    = { 1.0f, 0.0f };
        bodyOBB.axisY    = { 0.0f, 1.0f };

        Contact tmp[kMaxContactsPerPair];
        int k = 0;
        if (cb) {
            // normal a→b: a = наш body OBB, b = circle → circleIsA=false.
            k = CircleOBBContact(cb->WorldCenter(), cb->EffectiveRadius(),
                                 bodyOBB, tmp, /*circleIsA=*/false);
        } else if (bb) {
            k = OBBOBBContact(bodyOBB, MakeOBB(bb), tmp);
        } else {
            Vec2 obbVerts[4];
            {
                const Vec2 hx{ bodyOBB.halfSize.x, 0.0f };
                const Vec2 hy{ 0.0f, bodyOBB.halfSize.y };
                obbVerts[0] = { center.x - hx.x - hy.x, center.y - hx.y - hy.y };
                obbVerts[1] = { center.x + hx.x - hy.x, center.y + hx.y - hy.y };
                obbVerts[2] = { center.x + hx.x + hy.x, center.y + hx.y + hy.y };
                obbVerts[3] = { center.x - hx.x + hy.x, center.y - hx.y + hy.y };
            }
            PolygonView viewA{ obbVerts, 4 };
            std::vector<Vec2> wvB = pb->WorldVertices();
            PolygonView viewB{ wvB.data(), (int)wvB.size() };
            k = PolyPolyContact(viewA, viewB, tmp);
        }
        for (int i = 0; i < k && n < kMaxCapsuleContacts; ++i) out[n++] = tmp[i];
    }

    // 2-3. Cap circles. При bodyHalfY == 0 оба совпадают - тестируем один.
    const int capCount = (bodyHalfY > 1e-6f) ? 2 : 1;
    for (int ci = 0; ci < capCount; ++ci) {
        const float capSign = (ci == 0) ? -1.0f : 1.0f;
        const Vec2 capC { center.x, center.y + capSign * bodyHalfY };

        Contact tmp[kMaxContactsPerPair];
        int k = 0;
        if (cb) {
            // a = наш cap circle → передаём его первым, circleIsA здесь
            // неприменим (Circle-Circle): CircleCircleContact даёт normal a→b.
            k = CircleCircleContact(capC, radius,
                                    cb->WorldCenter(), cb->EffectiveRadius(), tmp);
        } else if (bb) {
            k = CircleOBBContact(capC, radius, MakeOBB(bb), tmp, /*circleIsA=*/true);
        } else {
            std::vector<Vec2> wvB = pb->WorldVertices();
            PolygonView viewB{ wvB.data(), (int)wvB.size() };
            k = CirclePolyContact(capC, radius, viewB, tmp, /*circleIsA=*/true);
        }
        for (int i = 0; i < k && n < kMaxCapsuleContacts; ++i) out[n++] = tmp[i];
    }

    for (int i = 0; i < n; ++i) { out[i].a = nullptr; out[i].b = b; }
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
            const float t = (rx * (-e.y) - ry * (-e.x)) * invDet;
            const float s = (dir.x * ry  - dir.y * rx) * invDet;
            if (t < 0.0f || t > maxT) continue;
            if (s < 0.0f || s > 1.0f) continue;
            if (t < bestT) {
                bestT = t;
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
