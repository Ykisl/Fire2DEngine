// Raycast / Overlap-запросы PhysicsWorld + Physics:: namespace глобальные
// функции. Narrowphase primitives (CircleCircle, OBBOBB, RayAABB, ...) живут
// в Narrowphase.cpp; здесь только composition + iteration через collider list.

#include "Fire2D/Physics/BoxCollider.h"
#include "Fire2D/Physics/CircleCollider.h"
#include "Fire2D/Physics/Collider.h"
#include "Fire2D/Physics/PhysicsWorld.h"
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

    std::vector<Collider*> result;
    result.reserve(candidates.size());
    for (Collider* c : candidates) {
        if (!c->gameObject || !c->gameObject->IsAlive()) continue;
        if (auto* cc = dynamic_cast<CircleCollider*>(c)) {
            if (detail::CircleCircle(center, radius, cc->WorldCenter(), cc->EffectiveRadius()))
                result.push_back(c);
        } else if (auto* bc = dynamic_cast<BoxCollider*>(c)) {
            if (detail::CircleOBB(center, radius, detail::MakeOBB(bc)))
                result.push_back(c);
        }
    }
    return result;
}

std::vector<Collider*> PhysicsWorld::OverlapBox(Vec2 center, Vec2 size) const {
    RebuildGrid();
    const Rect queryBox{ center.x - size.x*0.5f, center.y - size.y*0.5f, size.x, size.y };

    std::vector<Collider*> candidates;
    m_Grid.Query(queryBox, candidates);

    std::vector<Collider*> result;
    result.reserve(candidates.size());
    for (Collider* c : candidates) {
        if (!c->gameObject || !c->gameObject->IsAlive()) continue;
        if (auto* cc = dynamic_cast<CircleCollider*>(c)) {
            float px = cc->WorldCenter().x;
            if (px < queryBox.Left())  px = queryBox.Left();
            else if (px > queryBox.Right()) px = queryBox.Right();
            float py = cc->WorldCenter().y;
            if (py < queryBox.Bottom()) py = queryBox.Bottom();
            else if (py > queryBox.Top()) py = queryBox.Top();
            const float dx = cc->WorldCenter().x - px, dy = cc->WorldCenter().y - py;
            const float r  = cc->EffectiveRadius();
            if (dx*dx + dy*dy <= r*r) result.push_back(c);
        } else if (auto* bc = dynamic_cast<BoxCollider*>(c)) {
            if (detail::OBBRect(detail::MakeOBB(bc), queryBox))
                result.push_back(c);
        }
    }
    return result;
}

// --- SweepAABB (kinematic move-and-collide) ---------------------------------

PhysicsWorld::SweepAABBHit PhysicsWorld::SweepAABBWhere(
    Vec2 center, Vec2 halfSize, Vec2 delta,
    const ColliderPredicate& pred, bool hitTriggers) const
{
    SweepAABBHit out;
    out.position = center + delta;

    RebuildGrid();

    // Broadphase: bounding box, охватывающий и старт и конец path + halfSize.
    const Vec2 startMin = { center.x - halfSize.x, center.y - halfSize.y };
    const Vec2 startMax = { center.x + halfSize.x, center.y + halfSize.y };
    const Vec2 endMin   = { out.position.x - halfSize.x, out.position.y - halfSize.y };
    const Vec2 endMax   = { out.position.x + halfSize.x, out.position.y + halfSize.y };

    Rect pathAABB{
        std::min(startMin.x, endMin.x),
        std::min(startMin.y, endMin.y),
        std::max(startMax.x, endMax.x) - std::min(startMin.x, endMin.x),
        std::max(startMax.y, endMax.y) - std::min(startMin.y, endMin.y)
    };

    std::vector<Collider*> candidates;
    m_Grid.Query(pathAABB, candidates);

    // Iterative position-based depenetration. Несколько проходов нужны когда
    // push из одной коллизии вытаскивает в другую (corner / stacked solids).
    constexpr int   kMaxIters         = 4;
    constexpr float kPenetrationEps   = 0.0005f;
    constexpr float kFloorThreshold   = 0.7f;    // cos(~45°)

    float bestPen = 0.0f;
    Vec2  bestNormal { 0.0f, 0.0f };
    bool  anyContact = false;

    for (int iter = 0; iter < kMaxIters; ++iter) {
        bool pushed = false;

        for (Collider* c : candidates) {
            if (!c || !c->gameObject || !c->gameObject->IsAlive()) continue;
            if (!hitTriggers && c->isTrigger) continue;
            if (pred && !pred(c)) continue;

            Contact contacts[detail::kMaxContactsPerPair];
            const int n = detail::AABBVsColliderContact(out.position, halfSize, c, contacts);
            if (n == 0) continue;

            // === Manifold-level resolution === — на пару (self, c) выбираем
            // ОДИН контакт с max penetration и push'аем по нему один раз.
            // Узкое место предыдущей версии: face-on-face SAT возвращает 2
            // контакта с одинаковыми normal+pen → push был сделан дважды
            // (2× over-correction → джиттер игрока на полу каждый кадр).
            int bestIdx = -1;
            for (int i = 0; i < n; ++i) {
                if (contacts[i].penetration <= kPenetrationEps) continue;
                if (bestIdx < 0 || contacts[i].penetration > contacts[bestIdx].penetration) {
                    bestIdx = i;
                }
            }
            if (bestIdx < 0) continue;

            const auto& ct = contacts[bestIdx];
            // Convention narrowphase'а: normal == a→b (от нашего AABB к b).
            // Surface-normal pointing INTO body == -ct.normal.
            // Чтобы push'нуться ИЗ b, двигаем center вдоль -ct.normal на pen.
            if (!c->isTrigger) {
                out.position.x -= ct.normal.x * ct.penetration;
                out.position.y -= ct.normal.y * ct.penetration;
                pushed = true;
            }

            anyContact = true;

            // Surface normal для classification (поверхность → body).
            const Vec2 sn { -ct.normal.x, -ct.normal.y };

            // Primary normal — сильнейший по penetration (для report'а
            // в hit.normal).
            if (ct.penetration > bestPen) {
                bestPen = ct.penetration;
                bestNormal = sn;
            }

            // Аккумулируем classification flags от ВСЕХ контактов — если
            // body стоит на полу И касается стены, оба флага true. Раньше
            // эти флаги брались из primary normal'а единственного → wall с
            // большим pen скрывал grounded.
            if (sn.y >  kFloorThreshold) out.grounded = true;
            if (sn.y < -kFloorThreshold) out.ceiling  = true;
            if (std::fabs(sn.x) > kFloorThreshold) out.hitWall = true;
        }

        if (!pushed) break;
    }

    out.hit = anyContact;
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

// --- CCD: swept AABB-vs-AABB through Minkowski expansion --------------------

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

    // Не делаем RebuildGrid — Step phase 2 уже это сделал перед нашим
    // вызовом (CCD путь идёт в Phase 1 как раз ПЕРЕД RebuildGrid). Чтобы
    // CCD работал ДО Phase 2, итерируем m_Colliders напрямую с AABB фильтром.
    for (Collider* c : m_Colliders) {
        if (!c) continue;
        if (c == ignore) continue;
        if (c->isTrigger) continue;     // triggers ловятся обычным OnTrigger*
        if (!c->gameObject || !c->gameObject->IsAlive()) continue;

        const Rect b = c->GetBounds();
        // Quick AABB-AABB reject против path.
        if (b.x + b.width  < pathAABB.x) continue;
        if (b.y + b.height < pathAABB.y) continue;
        if (b.x > pathAABB.x + pathAABB.width)  continue;
        if (b.y > pathAABB.y + pathAABB.height) continue;

        // Minkowski expansion: B-AABB растёт на halfSize.
        const Vec2 boxMin = { b.x - halfSize.x,
                              b.y - halfSize.y };
        const Vec2 boxMax = { b.x + b.width  + halfSize.x,
                              b.y + b.height + halfSize.y };

        float toi;
        Vec2  normal;
        if (!SweptPointVsAABB(center, delta, boxMin, boxMax, toi, normal)) continue;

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

} // namespace Physics

} // namespace Fire2D
