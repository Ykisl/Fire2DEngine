// Narrowphase: OBB и convex-polygon примитивы.
// - MakeOBB / ProjectOBB
// - Boolean: OBBOBB, OBBRect
// - Manifold: OBBOBBContact (reference/incident face + Sutherland-Hodgman),
//             PolyPolyContact (SAT + face clip)

#include "Fire2D/Physics/BoxCollider.h"
#include "Physics/CollisionInternal.h"
#include "Physics/NarrowphaseInternal.h"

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

bool OBBRect(const OBB& b, Rect queryBox) {
    OBB q;
    q.center   = queryBox.Center();
    q.halfSize = { queryBox.width * 0.5f, queryBox.height * 0.5f };
    q.axisX    = { 1.0f, 0.0f };
    q.axisY    = { 0.0f, 1.0f };
    return OBBOBB(b, q);
}

namespace {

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

// Reference edge на box `b` — edge чья outward normal ближе всего к `n`.
inline void FindReferenceEdge(const OBB& b, Vec2 n,
                              Vec2& outV0, Vec2& outV1, Vec2& outNormal)
{
    Vec2 v[4]; OBBToVertices(b, v);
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
    Vec2 v[4]; OBBToVertices(b, v);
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

// Centroid (для определения направления normal a→b).
Vec2 PolyCentroid(const PolygonView& p) {
    Vec2 c{ 0, 0 };
    for (int i = 0; i < p.count; ++i) { c.x += p.verts[i].x; c.y += p.verts[i].y; }
    const float inv = 1.0f / static_cast<float>(p.count);
    return { c.x * inv, c.y * inv };
}

// Reference edge — edge с outward normal ближе всего к target n.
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

// --- OBB-OBB manifold через reference/incident face + Sutherland-Hodgman ---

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

// --- Convex polygon vs convex polygon (SAT + Sutherland-Hodgman face clip) ---
//
// Vertices в `verts[]` предполагаются в CCW порядке. Outward normal каждого
// edge (i → i+1) = perp_CW(edge) = (edge.y, -edge.x), normalized.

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

} // namespace Fire2D::detail
