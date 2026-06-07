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

} // namespace Physics

} // namespace Fire2D
