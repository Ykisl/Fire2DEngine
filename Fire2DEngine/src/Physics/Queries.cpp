// Raycast / Overlap-запросы PhysicsWorld.
// Narrowphase primitives - Narrowphase*.cpp / RayPrimitives.cpp;
// Sweep* - Sweep.cpp; SweepCCD - Ccd.cpp; Physics:: - PhysicsGlobals.cpp.

#include "Fire2D/Physics/Collider.h"
#include "Fire2D/Physics/ICompositeCollider.h"
#include "Fire2D/Physics/PhysicsWorld.h"
#include "Fire2D/Scene/GameObject.h"
#include "Physics/CollisionInternal.h"

#include <algorithm>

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

    // Composite colliders (tile grid): grid-DDA внутри реализации.
    for (Collider* c : m_CompositeColliders) {
        if (!c->gameObject || !c->gameObject->IsAlive()) continue;
        if (!hitTriggers && c->isTrigger) continue;
        if (pred && !pred(c)) continue;
        auto* comp = dynamic_cast<const ICompositeCollider*>(c);
        if (!comp) continue;

        float t;
        Vec2 p, n;
        if (comp->RaycastNearest(origin, dir, bestT, t, p, n)) {
            best.collider   = c;
            best.gameObject = c->gameObject;
            best.distance   = t;
            best.point      = p;
            best.normal     = n;
            bestT = t;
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

    // Composite colliders: ОДИН hit на composite (ближайший) - Unity
    // semantics: RaycastAll возвращает каждый collider не более раза.
    for (Collider* c : m_CompositeColliders) {
        if (!c->gameObject || !c->gameObject->IsAlive()) continue;
        if (!hitTriggers && c->isTrigger) continue;
        if (pred && !pred(c)) continue;
        auto* comp = dynamic_cast<const ICompositeCollider*>(c);
        if (!comp) continue;

        float t;
        Vec2 p, n;
        if (comp->RaycastNearest(origin, dir, maxDistance, t, p, n)) {
            RaycastHit hit;
            hit.collider   = c;
            hit.gameObject = c->gameObject;
            hit.distance   = t;
            hit.point      = p;
            hit.normal     = n;
            hits.push_back(hit);
        }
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
    // Объекты могут двигаться между Step'ами - пересобираем grid под актуальные
    // позиции. Cost = O(N) проходка; win - narrowphase запускается только по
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

} // namespace Fire2D
