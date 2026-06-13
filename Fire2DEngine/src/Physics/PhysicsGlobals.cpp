// namespace Physics:: — глобальный доступ к активному PhysicsWorld'у текущей
// сцены (Unity-style Physics.Raycast и т.п.). Application выставляет Current
// при смене сцены. Все обёртки null-safe: без мира — пустой результат /
// чистая трансляция.

#include "Fire2D/Physics/PhysicsWorld.h"

namespace Fire2D {
using namespace Math;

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
                                      Collider* ignore, bool hitTriggers,
                                      bool ignoreOneWay) {
    if (!s_Current) {
        PhysicsWorld::SweepAABBHit r;
        r.position = center + delta;
        return r;
    }
    return s_Current->SweepAABB(center, halfSize, delta, ignore, hitTriggers,
                                ignoreOneWay);
}

PhysicsWorld::SweepAABBHit SweepCapsule(Vec2 center, float radius, float halfHeight,
                                         Vec2 delta,
                                         Collider* ignore, bool hitTriggers,
                                         float groundSnap, float maxFloorAngle,
                                         bool ignoreOneWay) {
    if (!s_Current) {
        PhysicsWorld::SweepAABBHit r;
        r.position = center + delta;
        return r;
    }
    return s_Current->SweepCapsule(center, radius, halfHeight, delta,
                                    ignore, hitTriggers, groundSnap, maxFloorAngle,
                                    ignoreOneWay);
}

} // namespace Physics

} // namespace Fire2D
