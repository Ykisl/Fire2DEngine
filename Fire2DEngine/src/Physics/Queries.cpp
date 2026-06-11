// Raycast / Overlap-запросы PhysicsWorld + Physics:: namespace глобальные
// функции. Narrowphase primitives (CircleCircle, OBBOBB, RayAABB, ...) живут
// в Narrowphase.cpp; здесь только composition + iteration через collider list.

#include "Fire2D/Physics/BoxCollider.h"
#include "Fire2D/Physics/CircleCollider.h"
#include "Fire2D/Physics/Collider.h"
#include "Fire2D/Physics/ICompositeCollider.h"
#include "Fire2D/Physics/PhysicsWorld.h"
#include "Fire2D/Physics/PolygonCollider.h"
#include "Fire2D/Scene/GameObject.h"
#include "Physics/CollisionInternal.h"

#include <algorithm>
#include <cmath>

namespace Fire2D {
using namespace Math;

RaycastHit PhysicsWorld::RaycastWhere(Vec2 origin, Vec2 direction,
                                       float maxDistance, bool hitTriggers,
                                       const ColliderPredicate& pred) const
{
    Vec2 dir;
    if (!detail::NormalizeDir(direction, dir)) return {};

    RaycastHit best{};
    float bestT = maxDistance;

    for (Collider* c : m_Colliders) {
        if (!c->gameObject || !c->gameObject->IsAlive()) continue;
        if (!hitTriggers && c->isTrigger) continue;
        if (pred && !pred(c)) continue;

        RaycastHit hit;
        if (detail::TestRay(c, origin, dir, bestT, hit)) {
            best  = hit;
            bestT = hit.distance;
        }
    }
    return best;
}

std::vector<RaycastHit> PhysicsWorld::RaycastAllWhere(Vec2 origin, Vec2 direction,
                                                      float maxDistance, bool hitTriggers,
                                                      const ColliderPredicate& pred) const
{
    std::vector<RaycastHit> hits;
    Vec2 dir;
    if (!detail::NormalizeDir(direction, dir)) return hits;

    for (Collider* c : m_Colliders) {
        if (!c->gameObject || !c->gameObject->IsAlive()) continue;
        if (!hitTriggers && c->isTrigger) continue;
        if (pred && !pred(c)) continue;

        RaycastHit hit;
        if (detail::TestRay(c, origin, dir, maxDistance, hit))
            hits.push_back(hit);
    }

    std::sort(hits.begin(), hits.end(),
              [](const RaycastHit& a, const RaycastHit& b) {
                  return a.distance < b.distance;
              });
    return hits;
}

RaycastHit PhysicsWorld::Raycast(Vec2 origin, Vec2 direction,
                                 float maxDistance, bool hitTriggers) const
{
    return RaycastWhere(origin, direction, maxDistance, hitTriggers, nullptr);
}

std::vector<RaycastHit> PhysicsWorld::RaycastAll(Vec2 origin, Vec2 direction,
                                                 float maxDistance, bool hitTriggers) const
{
    return RaycastAllWhere(origin, direction, maxDistance, hitTriggers, nullptr);
}

// --- Overlap queries -------------------------------------------------------

std::vector<Collider*> PhysicsWorld::OverlapCircle(Vec2 center, float radius) const {
    // Объекты могут двигаться между Step'ами — пересобираем grid под актуальные
    // позиции. Cost = O(N) проходка; win — narrowphase запускается только по
    // candidates из grid.Query.
    RebuildGrid();
    const Rect queryAABB{ center.x - radius, center.y - radius,
                           radius * 2.0f,     radius * 2.0f };
    std::vector<Collider*> candidates;
    m_Grid.Query(queryAABB, candidates);
    // Composite colliders (tile grid) не в grid'е - по bounds-пересечению.
    for (Collider* c : m_CompositeColliders) {
        if (c->GetBounds().Intersects(queryAABB)) candidates.push_back(c);
    }

    std::vector<Collider*> result;
    result.reserve(candidates.size());
    for (Collider* c : candidates) {
        if (!c->gameObject || !c->gameObject->IsAlive()) continue;
        // Circle = вырожденная capsule (halfHeight == radius). Contact-base
        // dispatch покрывает все типы: Circle/Box/Polygon/Composite.
        if (auto* comp = dynamic_cast<const ICompositeCollider*>(c)) {
            Contact tmp[4];
            if (comp->ContactsVsCapsule(center, radius, radius, tmp, 4) > 0)
                result.push_back(c);
        } else {
            Contact tmp[detail::kMaxCapsuleContacts];
            if (detail::CapsuleVsColliderContact(center, radius, radius, c, tmp) > 0)
                result.push_back(c);
        }
    }
    return result;
}

std::vector<Collider*> PhysicsWorld::OverlapBox(Vec2 center, Vec2 size) const {
    RebuildGrid();
    const Rect queryBox{ center.x - size.x*0.5f, center.y - size.y*0.5f, size.x, size.y };
    const Vec2 halfSize{ size.x * 0.5f, size.y * 0.5f };

    std::vector<Collider*> candidates;
    m_Grid.Query(queryBox, candidates);
    for (Collider* c : m_CompositeColliders) {
        if (c->GetBounds().Intersects(queryBox)) candidates.push_back(c);
    }

    std::vector<Collider*> result;
    result.reserve(candidates.size());
    for (Collider* c : candidates) {
        if (!c->gameObject || !c->gameObject->IsAlive()) continue;
        // Contact-base dispatch: Circle/Box/Polygon/Composite единым путём.
        if (auto* comp = dynamic_cast<const ICompositeCollider*>(c)) {
            Contact tmp[4];
            if (comp->ContactsVsAABB(center, halfSize, tmp, 4) > 0)
                result.push_back(c);
        } else {
            Contact tmp[detail::kMaxContactsPerPair];
            if (detail::AABBVsColliderContact(center, halfSize, c, tmp) > 0)
                result.push_back(c);
        }
    }
    return result;
}

// --- SweepAABB (kinematic move-and-collide) ---------------------------------
//
// Axis-separated movement (X-фаза → Y-фаза) с проекцией push'а на движущуюся
// ось. Это standard pattern Celeste / Hollow Knight / классических 2D-платформеров,
// который formal'но устраняет SAT corner-snag: когда AABB пересекает внешний
// угол row'а из тайлов, min-overlap SAT мог выбрать X-ось и push'нуть игрока
// горизонтально назад (→ hitWall → velocity.x = 0 → "застрял на углу и упал").
// Axis-separated невозможен на corner потому что каждая ось резолвится отдельно
// и нет конкуренции "X-overlap vs Y-overlap" — push в X-фазе берёт только
// X-компоненту contact'а, в Y-фазе — Y-компоненту. SAT-min-axis ambiguity
// схлопывается потому что contact с |normal.x|≈0 даёт нулевой X-push
// (Y-фаза подхватит). Слопы (PolygonCollider с diagonal normal) тоже работают
// — diagonal contact в X-фазе пушит игрока на X-проекцию нормали (= игрок
// поднимается по наклону горизонтально), в Y-фазе берётся Y-компонент.
//
// Flag semantics — теперь semantic, без angle-threshold magic:
//   • hitWall  — X-фаза push'нула в направлении ПРОТИВ delta.x
//   • grounded — Y-фаза push'нула вверх при delta.y < 0
//   • ceiling  — Y-фаза push'нула вниз при delta.y > 0

PhysicsWorld::SweepAABBHit PhysicsWorld::SweepAABBWhere(
    Vec2 center, Vec2 halfSize, Vec2 delta,
    const ColliderPredicate& pred, bool hitTriggers) const
{
    SweepAABBHit out;
    out.position = center;

    RebuildGrid();

    // Broadphase: bounding box, охватывающий старт + end-position + halfSize.
    const Vec2 endPos { center.x + delta.x, center.y + delta.y };
    const Vec2 startMin = { center.x - halfSize.x, center.y - halfSize.y };
    const Vec2 startMax = { center.x + halfSize.x, center.y + halfSize.y };
    const Vec2 endMin   = { endPos.x - halfSize.x, endPos.y - halfSize.y };
    const Vec2 endMax   = { endPos.x + halfSize.x, endPos.y + halfSize.y };

    Rect pathAABB{
        std::min(startMin.x, endMin.x),
        std::min(startMin.y, endMin.y),
        std::max(startMax.x, endMax.x) - std::min(startMin.x, endMin.x),
        std::max(startMax.y, endMax.y) - std::min(startMin.y, endMin.y)
    };

    std::vector<Collider*> candidates;
    m_Grid.Query(pathAABB, candidates);
    // Composite colliders не в grid'е - добавляем по bounds-пересечению.
    for (Collider* c : m_CompositeColliders) {
        if (c->GetBounds().Intersects(pathAABB)) candidates.push_back(c);
    }

    constexpr int   kMaxIters       = 4;
    constexpr float kPenetrationEps = 0.0005f;
    // Composite colliders (tile grid) дают по контакту на пересечённый
    // примитив - буфер шире, чем kMaxContactsPerPair у обычных пар.
    constexpr int   kMaxSweepContacts = 32;

    float bestPen = 0.0f;
    Vec2  bestNormal { 0.0f, 0.0f };

    // Один проход для оси `axis` (0 = X, 1 = Y), уже после применения delta
    // этой оси к out.position. Iter loop конвергирует push'и (push из одной
    // коллизии может ввести в другую — corner / stacked solids).
    auto runAxisPass = [&](int axis, float deltaAxis) {
        for (int iter = 0; iter < kMaxIters; ++iter) {
            bool pushed = false;

            for (Collider* c : candidates) {
                if (!c || !c->gameObject || !c->gameObject->IsAlive()) continue;
                if (!hitTriggers && c->isTrigger) continue;
                if (pred && !pred(c)) continue;

                Contact contacts[kMaxSweepContacts];
                int n;
                if (auto* comp = dynamic_cast<const ICompositeCollider*>(c)) {
                    // Composite (TilemapCollider): per-tile контакты,
                    // internal-edge filtered.
                    n = comp->ContactsVsAABB(out.position, halfSize,
                                             contacts, kMaxSweepContacts);
                } else {
                    n = detail::AABBVsColliderContact(out.position, halfSize, c, contacts);
                }
                if (n == 0) continue;

                // Выбираем contact с max proj-depth на текущей оси. Это и есть
                // ключ axis-separated: SAT выбрал normal с некоторым углом,
                // но pushaем мы только axis-проекцию. Для axis-aligned Box
                // (тайл) normal чисто по оси, proj = penetration. Для polygon
                // (slope) normal диагональный, proj = penetration * |n.axis|.
                int   bestIdx  = -1;
                float bestProj = 0.0f;
                for (int i = 0; i < n; ++i) {
                    if (contacts[i].penetration <= kPenetrationEps) continue;
                    const float nAxis = (axis == 0) ? contacts[i].normal.x
                                                    : contacts[i].normal.y;
                    const float proj = contacts[i].penetration * std::fabs(nAxis);
                    if (proj <= kPenetrationEps) continue;
                    if (proj > bestProj) { bestProj = proj; bestIdx = i; }
                }
                if (bestIdx < 0) continue;

                const auto& ct = contacts[bestIdx];
                const float nAxis = (axis == 0) ? ct.normal.x : ct.normal.y;
                // Escape direction вдоль axis = -sign(nAxis), magnitude = proj.
                // (Эквивалент: -nAxis * (proj / |nAxis|).)
                const float pushAxis = (nAxis > 0.0f ? -1.0f : 1.0f) * bestProj;

                if (!c->isTrigger) {
                    if (axis == 0) out.position.x += pushAxis;
                    else           out.position.y += pushAxis;
                    pushed = true;
                }

                out.hit = true;

                // Flags — semantic, без angle thresholds.
                if (axis == 0) {
                    // hitWall: push идёт против direction of motion. Без
                    // движения по X "стенка" semantic'и не имеет — pure
                    // depenetration не считается hit'ом.
                    if (deltaAxis != 0.0f &&
                        ((pushAxis > 0.0f) != (deltaAxis > 0.0f))) {
                        out.hitWall = true;
                    }
                } else {
                    // grounded/ceiling — true при ЛЮБОМ Y-push'е соответствующего
                    // направления, независимо от delta.y. Иначе игрок стоящий
                    // неподвижно на полу (delta.y = 0) не получил бы grounded,
                    // что ломает game-code типа "if (grounded) allow jump".
                    if (pushAxis > 0.0f) out.grounded = true;
                    if (pushAxis < 0.0f) out.ceiling  = true;
                }

                // Primary normal — strongest по full penetration (caller info).
                if (ct.penetration > bestPen) {
                    bestPen    = ct.penetration;
                    bestNormal = { -ct.normal.x, -ct.normal.y };
                }
            }

            if (!pushed) break;
        }
    };

    out.position.x += delta.x;
    runAxisPass(0, delta.x);

    out.position.y += delta.y;
    runAxisPass(1, delta.y);

    out.normal = bestNormal;
    return out;
}

PhysicsWorld::SweepAABBHit PhysicsWorld::SweepAABB(
    Vec2 center, Vec2 halfSize, Vec2 delta,
    Collider* ignore, bool hitTriggers) const
{
    if (!ignore) {
        return SweepAABBWhere(center, halfSize, delta, nullptr, hitTriggers);
    }
    return SweepAABBWhere(center, halfSize, delta,
        [ignore](Collider* c) { return c != ignore; }, hitTriggers);
}

// --- SweepCapsule (kinematic move-and-collide, vertical capsule) -------------
//
// Resolve-семантика общая с Tilemap::MoveCapsule - см.
// detail::ResolveCapsuleMove (CollisionInternal.h). Здесь только сбор
// контактов: composite colliders (TilemapCollider) через ContactsVsCapsule,
// обычные Box/Circle/Polygon через CapsuleVsColliderContact.

PhysicsWorld::SweepAABBHit PhysicsWorld::SweepCapsuleWhere(
    Vec2 center, float radius, float halfHeight, Vec2 delta,
    const ColliderPredicate& pred, bool hitTriggers) const
{
    (void)hitTriggers;   // reserved (см. комментарий в collect-лямбде)
    RebuildGrid();

    // Broadphase: путь capsule AABB (start + end).
    const float effHH = (halfHeight > radius) ? halfHeight : radius;
    const Vec2 endPos { center.x + delta.x, center.y + delta.y };
    const float minX = std::min(center.x, endPos.x) - radius;
    const float minY = std::min(center.y, endPos.y) - effHH;
    const float maxX = std::max(center.x, endPos.x) + radius;
    const float maxY = std::max(center.y, endPos.y) + effHH;
    const Rect pathAABB{ minX, minY, maxX - minX, maxY - minY };

    std::vector<Collider*> candidates;
    m_Grid.Query(pathAABB, candidates);
    // Composite colliders не в grid'е (огромный bounds размазался бы на
    // тысячи cells) - добавляем по bounds-пересечению.
    for (Collider* c : m_CompositeColliders) {
        if (c->GetBounds().Intersects(pathAABB)) candidates.push_back(c);
    }

    auto res = detail::ResolveCapsuleMove(center, radius, halfHeight, delta,
        [&](Vec2 pos, Contact* out, int maxOut) {
            int n = 0;
            for (Collider* c : candidates) {
                if (!c || !c->gameObject || !c->gameObject->IsAlive()) continue;
                // Триггеры НИКОГДА не входят в resolve - контакт от триггера
                // физически оттолкнул бы тело (ResolveCapsuleMove не различает
                // push/no-push контакты). hitTriggers-параметр reserved для
                // будущего "report but don't push" режима.
                if (c->isTrigger) continue;
                if (pred && !pred(c)) continue;
                if (n >= maxOut) break;

                if (auto* comp = dynamic_cast<const ICompositeCollider*>(c)) {
                    n += comp->ContactsVsCapsule(pos, radius, halfHeight,
                                                 out + n, maxOut - n);
                } else {
                    Contact tmp[detail::kMaxCapsuleContacts];
                    const int k = detail::CapsuleVsColliderContact(
                        pos, radius, halfHeight, c, tmp);
                    for (int i = 0; i < k && n < maxOut; ++i) out[n++] = tmp[i];
                }
            }
            return n;
        });

    SweepAABBHit out;
    out.position = res.position;
    out.normal   = res.normal;
    out.hit      = res.hit;
    out.grounded = res.grounded;
    out.ceiling  = res.ceiling;
    out.hitWall  = res.hitX;
    return out;
}

PhysicsWorld::SweepAABBHit PhysicsWorld::SweepCapsule(
    Vec2 center, float radius, float halfHeight, Vec2 delta,
    Collider* ignore, bool hitTriggers) const
{
    if (!ignore) {
        return SweepCapsuleWhere(center, radius, halfHeight, delta,
                                  nullptr, hitTriggers);
    }
    return SweepCapsuleWhere(center, radius, halfHeight, delta,
        [ignore](Collider* c) { return c != ignore; }, hitTriggers);
}

// --- CCD: swept AABB через slab (Box obstacle) + bisection (non-Box) --------
//
// Box obstacle → slab method: точное analytical TOI через Minkowski-expanded
// AABB и slabs test. Fastest path, used for tile grids.
//
// Circle / Polygon obstacle → bisection: ~10 iter binary search по t∈[0,1]
// с static overlap test (CircleOBB / OBB-vs-Poly SAT) в midpoint. Универсально
// и точно (precision ~ 2^-10 ≈ 1e-3), но дороже на ~10x чем slab. Нужно
// чтобы тонкие пули не tunnel'или сквозь диагональные стенки polygon-террейна.
// (Раньше polygon обстракцию аппроксимировали GetBounds — пуля видела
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
            // No motion на оси — должен уже быть внутри.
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
// Используется bisection'ом — на каждом midpoint спрашиваем "overlap?" yes/no.
bool OverlapAABBVsCollider(Vec2 center, Vec2 halfSize, Collider* c) {
    detail::OBB ourOBB { center, halfSize, { 1.0f, 0.0f }, { 0.0f, 1.0f } };
    if (auto* cb = dynamic_cast<CircleCollider*>(c)) {
        return detail::CircleOBB(cb->WorldCenter(), cb->EffectiveRadius(), ourOBB);
    }
    if (auto* bb = dynamic_cast<BoxCollider*>(c)) {
        return detail::OBBOBB(ourOBB, detail::MakeOBB(bb));
    }
    if (auto* pb = dynamic_cast<PolygonCollider*>(c)) {
        // AABB vertices (axis-aligned — тривиально).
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

// Bisection TOI: для не-Box obstacle. center+delta*t — позиция тела на t.
// Кладёт toi/normal в out*. Возвращает false если miss (overlap=false на t=1).
bool SweptAABBVsColliderBisect(Vec2 center, Vec2 halfSize, Vec2 delta,
                                Collider* c, float& outToi, Vec2& outNormal)
{
    auto overlapAt = [&](float t) {
        return OverlapAABBVsCollider(
            { center.x + delta.x * t, center.y + delta.y * t }, halfSize, c);
    };

    // Уже overlapping на t=0 — bullet родился внутри. toi=0 с anti-delta normal'ью.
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
    Contact contacts[detail::kMaxContactsPerPair];
    const int n = detail::AABBVsColliderContact(pNorm, halfSize, c, contacts);

    if (n > 0) {
        // Pick deepest contact.
        int best = 0;
        for (int i = 1; i < n; ++i) {
            if (contacts[i].penetration > contacts[best].penetration) best = i;
        }
        // Contact.normal = a→b (от body к obstacle). CCDHit.normal — от surface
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
    // positions — точно для static obstacles (главный CCD use case),
    // приблизительно для dynamic.
    std::vector<Collider*> candidates;
    m_Grid.Query(pathAABB, candidates);

    for (Collider* c : candidates) {
        if (!c) continue;
        if (c == ignore) continue;
        if (c->isTrigger) continue;     // triggers ловятся обычным OnTrigger*
        if (!c->gameObject || !c->gameObject->IsAlive()) continue;

        float toi;
        Vec2  normal;
        bool  hit = false;

        if (dynamic_cast<BoxCollider*>(c)) {
            // Axis-aligned box obstacle — analytical slab method.
            const Rect b = c->GetBounds();
            const Vec2 boxMin = { b.x - halfSize.x,
                                  b.y - halfSize.y };
            const Vec2 boxMax = { b.x + b.width  + halfSize.x,
                                  b.y + b.height + halfSize.y };
            hit = SweptPointVsAABB(center, delta, boxMin, boxMax, toi, normal);
        } else {
            // Circle / Polygon obstacle — bisection TOI.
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

// --- Глобальный доступ -----------------------------------------------------

namespace {
    PhysicsWorld* s_Current = nullptr;
}

namespace Physics {

PhysicsWorld* Current()                        { return s_Current; }
void          SetCurrent(PhysicsWorld* world)  { s_Current = world; }

RaycastHit Raycast(Vec2 origin, Vec2 direction, float maxDistance, bool hitTriggers) {
    return s_Current ? s_Current->Raycast(origin, direction, maxDistance, hitTriggers)
                     : RaycastHit{};
}

std::vector<RaycastHit> RaycastAll(Vec2 origin, Vec2 direction,
                                    float maxDistance, bool hitTriggers) {
    return s_Current ? s_Current->RaycastAll(origin, direction, maxDistance, hitTriggers)
                     : std::vector<RaycastHit>{};
}

std::vector<Collider*> OverlapCircle(Vec2 center, float radius) {
    return s_Current ? s_Current->OverlapCircle(center, radius) : std::vector<Collider*>{};
}

std::vector<Collider*> OverlapBox(Vec2 center, Vec2 size) {
    return s_Current ? s_Current->OverlapBox(center, size) : std::vector<Collider*>{};
}

PhysicsWorld::SweepAABBHit SweepAABB(Vec2 center, Vec2 halfSize, Vec2 delta,
                                      Collider* ignore, bool hitTriggers) {
    if (!s_Current) {
        PhysicsWorld::SweepAABBHit r;
        r.position = center + delta;
        return r;
    }
    return s_Current->SweepAABB(center, halfSize, delta, ignore, hitTriggers);
}

PhysicsWorld::SweepAABBHit SweepCapsule(Vec2 center, float radius, float halfHeight,
                                         Vec2 delta,
                                         Collider* ignore, bool hitTriggers) {
    if (!s_Current) {
        PhysicsWorld::SweepAABBHit r;
        r.position = center + delta;
        return r;
    }
    return s_Current->SweepCapsule(center, radius, halfHeight, delta,
                                    ignore, hitTriggers);
}

} // namespace Physics

} // namespace Fire2D
