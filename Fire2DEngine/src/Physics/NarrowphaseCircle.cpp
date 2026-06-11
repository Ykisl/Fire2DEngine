// Narrowphase: circle-примитивы.
// - Boolean: CircleCircle, CircleOBB
// - Manifold: CircleCircleContact, CircleOBBContact, CirclePolyContact

#include "Physics/CollisionInternal.h"
#include "Physics/NarrowphaseInternal.h"

#include <cmath>
#include <limits>

namespace Fire2D::detail {
using namespace Math;

bool CircleCircle(Vec2 ca, float ra, Vec2 cb, float rb) {
    const float dx = ca.x - cb.x, dy = ca.y - cb.y;
    const float rs = ra + rb;
    return dx*dx + dy*dy <= rs*rs;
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

// --- Circle vs convex polygon -----------------------------------------------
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

} // namespace Fire2D::detail
