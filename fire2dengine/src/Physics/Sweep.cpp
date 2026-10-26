// Kinematic move-and-collide: SweepAABB (axis-separated depenetration) и
// SweepCapsule (max-pen resolve с floor-вертикализацией, см. CapsuleResolve.h).
// Оба видят composite colliders (TilemapCollider) через ICompositeCollider.

#include "Fire2D/Math/Common.h"
#include "Fire2D/Physics/Collider.h"
#include "Fire2D/Physics/ICompositeCollider.h"
#include "Fire2D/Physics/PhysicsWorld.h"
#include "Fire2D/Scene/GameObject.h"
#include "Physics/CapsuleResolve.h"
#include "Physics/CollisionInternal.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace Fire2D {
using namespace Math;

// --- SweepAABB (kinematic move-and-collide) ---------------------------------
//
// Axis-separated movement (X-фаза → Y-фаза) с проекцией push'а на движущуюся
// ось. Это standard pattern Celeste / Hollow Knight / классических 2D-платформеров,
// который formal'но устраняет SAT corner-snag: когда AABB пересекает внешний
// угол row'а из тайлов, min-overlap SAT мог выбрать X-ось и push'нуть игрока
// горизонтально назад (→ hitWall → velocity.x = 0 → "застрял на углу и упал").
// Axis-separated невозможен на corner потому что каждая ось резолвится отдельно
// и нет конкуренции "X-overlap vs Y-overlap" - push в X-фазе берёт только
// X-компоненту contact'а, в Y-фазе - Y-компоненту. SAT-min-axis ambiguity
// схлопывается потому что contact с |normal.x|≈0 даёт нулевой X-push
// (Y-фаза подхватит). Слопы (PolygonCollider с diagonal normal) тоже работают
// - diagonal contact в X-фазе пушит игрока на X-проекцию нормали (= игрок
// поднимается по наклону горизонтально), в Y-фазе берётся Y-компонент.
//
// Flag semantics - semantic, без angle-threshold magic:
//   • hitWall  - X-фаза push'нула в направлении ПРОТИВ delta.x
//   • grounded - Y-фаза push'нула вверх
//   • ceiling  - Y-фаза push'нула вниз

PhysicsWorld::SweepAABBHit PhysicsWorld::SweepAABBWhere(
    Vec2 center, Vec2 halfSize, Vec2 delta,
    const ColliderPredicate& pred, bool hitTriggers, bool ignoreOneWay) const
{
    SweepAABBHit out;
    out.position = center;

    // One-way ref: низ тела в начале move'а. drop-through (ignoreOneWay) →
    // -FLT_MAX = "пришёл не сверху" → one-way пропускаются.
    const float oneWayRef = ignoreOneWay ? -3.4e38f
                                         : (center.y - halfSize.y);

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
    // коллизии может ввести в другую - corner / stacked solids).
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
                                             contacts, kMaxSweepContacts,
                                             oneWayRef);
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

                // Flags - semantic, без angle thresholds.
                if (axis == 0) {
                    // hitWall: push идёт против direction of motion. Без
                    // движения по X "стенка" semantic'и не имеет - pure
                    // depenetration не считается hit'ом.
                    if (deltaAxis != 0.0f &&
                        ((pushAxis > 0.0f) != (deltaAxis > 0.0f))) {
                        out.hitWall = true;
                    }
                } else {
                    // grounded/ceiling - true при ЛЮБОМ Y-push'е соответствующего
                    // направления, независимо от delta.y. Иначе игрок стоящий
                    // неподвижно на полу (delta.y = 0) не получил бы grounded,
                    // что ломает game-code типа "if (grounded) allow jump".
                    if (pushAxis > 0.0f) {
                        out.grounded    = true;
                        out.floorNormal = { -ct.normal.x, -ct.normal.y };
                    }
                    if (pushAxis < 0.0f) out.ceiling  = true;
                }

                // Primary normal - strongest по full penetration (caller info).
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
    Collider* ignore, bool hitTriggers, bool ignoreOneWay) const
{
    if (!ignore) {
        return SweepAABBWhere(center, halfSize, delta, nullptr, hitTriggers,
                              ignoreOneWay);
    }
    return SweepAABBWhere(center, halfSize, delta,
        [ignore](Collider* c) { return c != ignore; }, hitTriggers, ignoreOneWay);
}

// --- SweepCapsule (kinematic move-and-collide, vertical capsule) -------------
//
// Resolve-семантика общая с Tilemap::MoveCapsule - см.
// detail::ResolveCapsuleMove (CapsuleResolve.h). Здесь только сбор
// контактов: composite colliders (TilemapCollider) через ContactsVsCapsule,
// обычные Box/Circle/Polygon через CapsuleVsColliderContact.

PhysicsWorld::SweepAABBHit PhysicsWorld::SweepCapsuleWhere(
    Vec2 center, float radius, float halfHeight, Vec2 delta,
    const ColliderPredicate& pred, bool hitTriggers, float groundSnap,
    float maxFloorAngle, bool ignoreOneWay) const
{
    (void)hitTriggers;   // reserved (см. комментарий в collect-лямбде)
    RebuildGrid();

    // Угол → cos-порог floor-классификации. Анти-флап допуск +0.01 рад
    // (~0.57°) В УГЛОВОМ пространстве: поверхность ровно на границе
    // (float-шум normalize'а, классика - ровно-45° склон при default'е)
    // гарантированно пол. Допуск в cos-пространстве (cos(a) - const) был бы
    // нелинеен: у нуля admitted-угол раздувался до +6.8°.
    const float floorNy = Clamp(std::cos(maxFloorAngle + 0.01f), 0.05f, 0.999f);

    // Broadphase: путь capsule AABB (start + end).
    const float effHH = (halfHeight > radius) ? halfHeight : radius;
    // One-way ref: низ капсулы в начале move'а. drop-through → -FLT_MAX.
    const float oneWayRef = ignoreOneWay ? -3.4e38f : (center.y - effHH);
    const Vec2 endPos { center.x + delta.x, center.y + delta.y };
    const float minX = std::min(center.x, endPos.x) - radius;
    const float minY = std::min(center.y, endPos.y) - effHH - groundSnap;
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
                                                 out + n, maxOut - n, oneWayRef);
                } else {
                    Contact tmp[detail::kMaxCapsuleContacts];
                    const int k = detail::CapsuleVsColliderContact(
                        pos, radius, halfHeight, c, tmp);
                    for (int i = 0; i < k && n < maxOut; ++i) out[n++] = tmp[i];
                }
            }
            return n;
        }, groundSnap, floorNy);

    SweepAABBHit out;
    out.position    = res.position;
    out.normal      = res.normal;
    out.floorNormal = res.floorNormal;
    out.hit         = res.hit;
    out.grounded    = res.grounded;
    out.ceiling     = res.ceiling;
    out.hitWall     = res.hitX;
    return out;
}

PhysicsWorld::SweepAABBHit PhysicsWorld::SweepCapsule(
    Vec2 center, float radius, float halfHeight, Vec2 delta,
    Collider* ignore, bool hitTriggers, float groundSnap,
    float maxFloorAngle, bool ignoreOneWay) const
{
    if (!ignore) {
        return SweepCapsuleWhere(center, radius, halfHeight, delta,
                                  nullptr, hitTriggers, groundSnap, maxFloorAngle,
                                  ignoreOneWay);
    }
    return SweepCapsuleWhere(center, radius, halfHeight, delta,
        [ignore](Collider* c) { return c != ignore; }, hitTriggers, groundSnap,
        maxFloorAngle, ignoreOneWay);
}

} // namespace Fire2D
