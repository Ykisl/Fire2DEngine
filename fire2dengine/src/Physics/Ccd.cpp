// CCD (Continuous Collision Detection):
// - SweepCCD: TOI sweep - slab method для Box obstacles (analytical),
//   bisection для Circle/Polygon.
// - IntegrateCCD: integrate-ветка для Rigidbody2D с useCCD=true - iterative
//   TOI sweep с bounce'ом вместо teleport'а (анти-tunneling для bullets).

#include "Fire2D/Physics/BoxCollider.h"
#include "Fire2D/Physics/CircleCollider.h"
#include "Fire2D/Physics/ICompositeCollider.h"
#include "Fire2D/Physics/PhysicsWorld.h"
#include "Fire2D/Physics/PolygonCollider.h"
#include "Fire2D/Physics/Rigidbody2D.h"
#include "Fire2D/Scene/GameObject.h"
#include "Physics/CollisionInternal.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <vector>

namespace Fire2D {
using namespace Math;

// ===========================================================================
// IntegrateCCD - CCD path в Phase 1 (вызывается из IntegrateBodies)
// ===========================================================================

void PhysicsWorld::IntegrateCCD(Rigidbody2D* rb, float dt) {
    // Найти sibling collider (для halfSize + self-ignore во время sweep'а).
    // Если у body нет collider'а, CCD некуда применять - fallback teleport.
    Collider* self = nullptr;
    for (Collider* c : m_Colliders) {
        if (c->gameObject == rb->gameObject) { self = c; break; }
    }
    if (!self) {
        const Vec2 pos = rb->gameObject->transform.position();
        rb->gameObject->transform.SetPosition(Vec2{
            pos.x + rb->velocity.x * dt,
            pos.y + rb->velocity.y * dt
        });
        return;
    }

    // halfSize фиксируется в начале (на основе initial bounds). Если body
    // вращается во время CCD-итераций, halfSize стабилен - иначе bounds
    // меняются и sweep становится несогласованным.
    const Rect initialBounds = self->GetBounds();
    const Vec2 halfSize = { initialBounds.width  * 0.5f,
                             initialBounds.height * 0.5f };

    float remaining = dt;
    constexpr int kMaxIter = 4;
    constexpr float kBackOff = 1e-4f;

    for (int iter = 0; iter < kMaxIter && remaining > 1e-6f; ++iter) {
        const Vec2 vel = rb->velocity;
        const float speedSq = vel.x * vel.x + vel.y * vel.y;
        if (speedSq < 1e-12f) break;

        const Vec2 delta = { vel.x * remaining, vel.y * remaining };

        // Sweep center - actual bounds center в данный момент (учитывает
        // collider offset + промежуточные позиции от прошлой итерации).
        const Rect curBounds = self->GetBounds();
        const Vec2 sweepCenter = {
            curBounds.x + curBounds.width  * 0.5f,
            curBounds.y + curBounds.height * 0.5f
        };

        const CCDHit hit = SweepCCD(sweepCenter, halfSize, delta, self);

        if (!hit.hit || hit.toi >= 1.0f) {
            // No collision - full move.
            const Vec2 pos = rb->gameObject->transform.position();
            rb->gameObject->transform.SetPosition(Vec2{
                pos.x + delta.x, pos.y + delta.y
            });
            return;
        }

        // Advance до TOI с small back-off - иначе следующая итерация
        // мгновенно re-collide'ит в той же точке (toi=0 floods iter limit).
        const float advance = std::max(0.0f, hit.toi - kBackOff);
        const Vec2 pos = rb->gameObject->transform.position();
        rb->gameObject->transform.SetPosition(Vec2{
            pos.x + delta.x * advance,
            pos.y + delta.y * advance
        });

        // --- CCD collision events ----------------------------------------
        // Эмитим OnCollisionEnter на обеих сторонах. Без этого CCD-bullet
        // bounce'ался бы молча - Phase 4 narrowphase не находит overlap
        // (мы стоим на TOI - backoff, ВНЕ обстракции) и Phase 5 events не
        // выстреливают. Игра не могла бы реагировать на удар пули.
        //
        // Synthesize Contact: normal a→b convention (от self к obstacle).
        // CCDHit.normal - от surface в сторону тела, инвертируем.
        // penetration = 0 (мы остановились на TOI, никакого overlap'а).
        Contact ctc;
        ctc.a           = self;
        ctc.b           = hit.collider;
        ctc.normal      = { -hit.normal.x, -hit.normal.y };
        ctc.point       = hit.point;
        ctc.penetration = 0.0f;

        auto* selfGO = self->gameObject;
        auto* hitGO  = hit.collider ? hit.collider->gameObject : nullptr;
        // Если user в OnCollisionEnter сделает Destroy() - IsAlive guard
        // защищает второй dispatch + остаток iter loop'а ниже.
        if (selfGO && selfGO->IsAlive()) selfGO->OnCollisionEnter(hit.collider, ctc);
        if (hitGO  && hitGO->IsAlive())  hitGO->OnCollisionEnter(self, ctc);
        if (!selfGO || !selfGO->IsAlive()) return;  // bullet self-destructed

        // Bounce velocity по surface normal (с restitution).
        const float vDotN = vel.x * hit.normal.x + vel.y * hit.normal.y;
        if (vDotN < 0.0f) {  // moving into surface
            const float reaction = -(1.0f + rb->restitution) * vDotN;
            rb->velocity.x += hit.normal.x * reaction;
            rb->velocity.y += hit.normal.y * reaction;
        }

        remaining = remaining * (1.0f - hit.toi);
    }
}

// ===========================================================================
// SweepCCD - swept AABB через slab (Box obstacle) + bisection (non-Box)
// ===========================================================================
//
// Box obstacle → slab method: точное analytical TOI через Minkowski-expanded
// AABB и slabs test. Fastest path, used for tile grids.
//
// Circle / Polygon obstacle → bisection: ~10 iter binary search по t∈[0,1]
// с static overlap test (CircleOBB / OBB-vs-Poly SAT) в midpoint. Универсально
// и точно (precision ~ 2^-10 ≈ 1e-3), но дороже на ~10x чем slab. Нужно
// чтобы тонкие пули не tunnel'или сквозь диагональные стенки polygon-террейна.
// (Раньше polygon обстракцию аппроксимировали GetBounds - пуля видела
// phantom-AABB вокруг ramp'а и могла "ударяться о воздух" или, наоборот,
// проскакивать угол.)

namespace {

// Slab-method TOI: точка A с delta vs AABB[B - hExp, B + hExp].
// hExp = halfSize_A + halfSize_B (Minkowski sum, B становится точкой-в-AABB).
// Возвращает TOI ∈ [0, 1] и сторону входа (axis + sign → surface normal
// указывает ОТ surface В сторону движущегося тела).
bool SweptPointVsAABB(Vec2 A, Vec2 delta,
                       Vec2 boxMin, Vec2 boxMax,
                       float& outToi, Vec2& outNormal)
{
    float tEnter = 0.0f;
    float tExit  = 1.0f;
    int   enterAxis = -1;
    float enterSign = 0.0f;

    const float a[2] = { A.x, A.y };
    const float d[2] = { delta.x, delta.y };
    const float mn[2] = { boxMin.x, boxMin.y };
    const float mx[2] = { boxMax.x, boxMax.y };

    for (int axis = 0; axis < 2; ++axis) {
        if (std::fabs(d[axis]) < 1e-9f) {
            // No motion на оси - должен уже быть внутри.
            if (a[axis] < mn[axis] || a[axis] > mx[axis]) return false;
            continue;
        }
        float t1 = (mn[axis] - a[axis]) / d[axis];
        float t2 = (mx[axis] - a[axis]) / d[axis];
        float entrySign = (d[axis] > 0.0f) ? -1.0f : 1.0f; // normal of entry face
        if (t1 > t2) { std::swap(t1, t2); entrySign = -entrySign; }
        if (t1 > tEnter) {
            tEnter    = t1;
            enterAxis = axis;
            enterSign = entrySign;
        }
        if (t2 < tExit) tExit = t2;
        if (tEnter > tExit) return false;
    }

    if (tEnter < 0.0f || tEnter > 1.0f) return false;

    if (enterAxis < 0) {
        // Уже внутри expanded box на t=0 (бывает если bullet родился внутри
        // стены). Возвращаем zero-TOI с normal противоположной delta'е чтобы
        // bounce оттолкнул.
        outToi = 0.0f;
        const float ml = std::sqrt(delta.x*delta.x + delta.y*delta.y);
        outNormal = ml > 1e-6f ? Vec2{ -delta.x / ml, -delta.y / ml } : Vec2{ 0.0f, 1.0f };
        return true;
    }

    outToi = tEnter;
    outNormal = (enterAxis == 0) ? Vec2{ enterSign, 0.0f }
                                  : Vec2{ 0.0f, enterSign };
    return true;
}

// Static overlap test: axis-aligned AABB на (center, halfSize) vs collider c.
// Используется bisection'ом - на каждом midpoint спрашиваем "overlap?" yes/no.
bool OverlapAABBVsCollider(Vec2 center, Vec2 halfSize, Collider* c) {
    detail::OBB ourOBB { center, halfSize, { 1.0f, 0.0f }, { 0.0f, 1.0f } };
    if (auto* comp = dynamic_cast<const ICompositeCollider*>(c)) {
        // Composite (tile grid): boolean overlap через contact-генерацию.
        Contact tmp[4];
        return comp->ContactsVsAABB(center, halfSize, tmp, 4) > 0;
    }
    if (auto* cb = dynamic_cast<CircleCollider*>(c)) {
        return detail::CircleOBB(cb->WorldCenter(), cb->EffectiveRadius(), ourOBB);
    }
    if (auto* bb = dynamic_cast<BoxCollider*>(c)) {
        return detail::OBBOBB(ourOBB, detail::MakeOBB(bb));
    }
    if (auto* pb = dynamic_cast<PolygonCollider*>(c)) {
        // AABB vertices (axis-aligned - тривиально).
        const Vec2 obbVerts[4] = {
            { center.x - halfSize.x, center.y - halfSize.y },
            { center.x + halfSize.x, center.y - halfSize.y },
            { center.x + halfSize.x, center.y + halfSize.y },
            { center.x - halfSize.x, center.y + halfSize.y }
        };
        detail::PolygonView viewA { obbVerts, 4 };
        std::vector<Vec2> wvB = pb->WorldVertices();
        detail::PolygonView viewB { wvB.data(), static_cast<int>(wvB.size()) };
        Contact tmp[detail::kMaxContactsPerPair];
        return detail::PolyPolyContact(viewA, viewB, tmp) > 0;
    }
    return false;
}

// Bisection TOI: для не-Box obstacle. center+delta*t - позиция тела на t.
// Кладёт toi/normal в out*. Возвращает false если miss (overlap=false на t=1).
bool SweptAABBVsColliderBisect(Vec2 center, Vec2 halfSize, Vec2 delta,
                                Collider* c, float& outToi, Vec2& outNormal)
{
    auto overlapAt = [&](float t) {
        return OverlapAABBVsCollider(
            { center.x + delta.x * t, center.y + delta.y * t }, halfSize, c);
    };

    // Уже overlapping на t=0 - bullet родился внутри. toi=0 с anti-delta normal'ью.
    if (overlapAt(0.0f)) {
        outToi = 0.0f;
        const float ml = std::sqrt(delta.x * delta.x + delta.y * delta.y);
        outNormal = ml > 1e-6f
            ? Vec2{ -delta.x / ml, -delta.y / ml }
            : Vec2{ 0.0f, 1.0f };
        return true;
    }
    // Промах: на конце пути overlap'а нет.
    if (!overlapAt(1.0f)) return false;

    // Binary search earliest t ∈ (0,1] где overlap становится true.
    float lo = 0.0f, hi = 1.0f;
    constexpr int kBisectIters = 10;  // precision = 2^-10 ≈ 1e-3
    for (int i = 0; i < kBisectIters; ++i) {
        const float mid = (lo + hi) * 0.5f;
        if (overlapAt(mid)) hi = mid;
        else                lo = mid;
    }
    outToi = hi;

    // Normal: запрашиваем narrowphase чуть глубже toi, чтобы SAT поймал
    // clean contact (на самом TOI penetration ≈ 0 → SAT axis вычисляется
    // на численном шуме). +1e-3 в delta-fraction'е достаточно.
    const float tNorm = std::min(1.0f, hi + 1e-3f);
    const Vec2  pNorm { center.x + delta.x * tNorm, center.y + delta.y * tNorm };
    constexpr int kMaxCcdContacts = 8;
    Contact contacts[kMaxCcdContacts];
    int n;
    if (auto* comp = dynamic_cast<const ICompositeCollider*>(c)) {
        n = comp->ContactsVsAABB(pNorm, halfSize, contacts, kMaxCcdContacts);
    } else {
        n = detail::AABBVsColliderContact(pNorm, halfSize, c, contacts);
    }

    if (n > 0) {
        // Pick deepest contact.
        int best = 0;
        for (int i = 1; i < n; ++i) {
            if (contacts[i].penetration > contacts[best].penetration) best = i;
        }
        // Contact.normal = a→b (от body к obstacle). CCDHit.normal - от surface
        // в сторону body = -contact.normal.
        outNormal = { -contacts[best].normal.x, -contacts[best].normal.y };
    } else {
        // Degenerate (shouldn't happen at hi+ε with confirmed overlap). Fallback.
        const float ml = std::sqrt(delta.x * delta.x + delta.y * delta.y);
        outNormal = ml > 1e-6f
            ? Vec2{ -delta.x / ml, -delta.y / ml }
            : Vec2{ 0.0f, 1.0f };
    }
    return true;
}

} // namespace

PhysicsWorld::CCDHit PhysicsWorld::SweepCCD(
    Vec2 center, Vec2 halfSize, Vec2 delta,
    Collider* ignore) const
{
    CCDHit best;

    // Broadphase path AABB.
    const Vec2 endCenter = { center.x + delta.x, center.y + delta.y };
    const float minX = std::min(center.x - halfSize.x, endCenter.x - halfSize.x);
    const float minY = std::min(center.y - halfSize.y, endCenter.y - halfSize.y);
    const float maxX = std::max(center.x + halfSize.x, endCenter.x + halfSize.x);
    const float maxY = std::max(center.y + halfSize.y, endCenter.y + halfSize.y);
    const Rect pathAABB{ minX, minY, maxX - minX, maxY - minY };

    // Grid query вместо O(N) прохода m_Colliders. Step делает RebuildGrid
    // в Phase 0 (до integrate), так что grid отражает post-last-frame
    // positions - точно для static obstacles (главный CCD use case),
    // приблизительно для dynamic.
    std::vector<Collider*> candidates;
    m_Grid.Query(pathAABB, candidates);
    // Composite colliders (tile grid) не в grid'е - по bounds-пересечению.
    // Без этого CCD-bullets туннелировали сквозь тайловые стены.
    for (Collider* c : m_CompositeColliders) {
        if (c->GetBounds().Intersects(pathAABB)) candidates.push_back(c);
    }

    for (Collider* c : candidates) {
        if (!c) continue;
        if (c == ignore) continue;
        if (c->isTrigger) continue;     // triggers ловятся обычным OnTrigger*
        if (!c->gameObject || !c->gameObject->IsAlive()) continue;

        float toi = 1.0f;
        Vec2  normal;
        bool  hit = false;

        if (auto* comp = dynamic_cast<const ICompositeCollider*>(c)) {
            // Composite (tile grid): ray-based TOI. Bisection здесь не
            // работает - она требует overlap в КОНЦЕ пути, а bullet к t=1
            // уже пролетел тонкую стену насквозь. Лучи из центра и углов
            // AABB вдоль delta, earliest hit. Слегка приближённо для
            // slope-носиков между лучами - для bullets vs стены достаточно.
            const float dlen = std::sqrt(delta.x * delta.x + delta.y * delta.y);
            if (dlen < 1e-6f) continue;
            const Vec2 dirN{ delta.x / dlen, delta.y / dlen };
            const Vec2 origins[5] = {
                center,
                { center.x - halfSize.x, center.y - halfSize.y },
                { center.x + halfSize.x, center.y - halfSize.y },
                { center.x + halfSize.x, center.y + halfSize.y },
                { center.x - halfSize.x, center.y + halfSize.y },
            };
            float bestDist = FLT_MAX;
            Vec2  bestN{ 0.0f, 1.0f };
            for (const Vec2& o : origins) {
                float t;
                Vec2 p, n;
                if (comp->RaycastNearest(o, dirN, dlen, t, p, n) && t < bestDist) {
                    bestDist = t;
                    bestN    = n;
                }
            }
            if (bestDist < FLT_MAX) {
                hit    = true;
                toi    = std::max(0.0f, (bestDist - 1e-3f) / dlen);
                normal = bestN;   // RaycastNearest: наружу solid'а = к body
            }
        } else if (dynamic_cast<BoxCollider*>(c)) {
            // Axis-aligned box obstacle - analytical slab method.
            const Rect b = c->GetBounds();
            const Vec2 boxMin = { b.x - halfSize.x,
                                  b.y - halfSize.y };
            const Vec2 boxMax = { b.x + b.width  + halfSize.x,
                                  b.y + b.height + halfSize.y };
            hit = SweptPointVsAABB(center, delta, boxMin, boxMax, toi, normal);
        } else {
            // Circle / Polygon obstacle - bisection TOI.
            hit = SweptAABBVsColliderBisect(center, halfSize, delta, c, toi, normal);
        }

        if (!hit) continue;

        if (toi < best.toi) {
            best.toi      = toi;
            best.collider = c;
            best.normal   = normal;
            best.point    = { center.x + delta.x * toi, center.y + delta.y * toi };
            best.hit      = true;
        }
    }

    return best;
}

} // namespace Fire2D
