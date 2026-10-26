#include "Fire2D/Tilemap/TilemapCollider.h"
#include "Fire2D/Tilemap/Tilemap.h"
#include "Fire2D/Core/Log.h"

namespace Fire2D {

void TilemapCollider::OnAttach() {
    // Авто-resolve: компонент типично добавляется на сам Tilemap GameObject.
    if (!tilemap) {
        tilemap = dynamic_cast<Tilemap*>(gameObject);
        if (!tilemap) {
            FIRE2D_WARN("TilemapCollider: gameObject не является Tilemap'ом и "
                        "tilemap не задан вручную - коллайдер будет пустым");
        }
    }
    Collider::OnAttach();   // регистрация в PhysicsWorld
}

Rect TilemapCollider::GetBounds() const {
    if (!tilemap) return {};
    return tilemap->ComputeUsedBounds();
}

int TilemapCollider::ContactsVsAABB(Math::Vec2 center, Math::Vec2 halfSize,
                                     Contact* out, int maxOut,
                                     float oneWayRefBottom) const {
    if (!tilemap) return 0;
    const int n = tilemap->CollectAABBContacts(center, halfSize, out, maxOut,
                                               oneWayRefBottom);
    for (int i = 0; i < n; ++i) out[i].b = const_cast<TilemapCollider*>(this);
    return n;
}

int TilemapCollider::ContactsVsCapsule(Math::Vec2 center, float radius, float halfHeight,
                                        Contact* out, int maxOut,
                                        float oneWayRefBottom) const {
    if (!tilemap) return 0;
    const int n = tilemap->CollectCapsuleContacts(center, radius, halfHeight,
                                                  out, maxOut, oneWayRefBottom);
    for (int i = 0; i < n; ++i) out[i].b = const_cast<TilemapCollider*>(this);
    return n;
}

int TilemapCollider::ContactsVsConvex(const Math::Vec2* worldVerts, int count,
                                       Contact* out, int maxOut) const {
    if (!tilemap) return 0;
    const int n = tilemap->CollectConvexContacts(worldVerts, count, out, maxOut);
    for (int i = 0; i < n; ++i) out[i].b = const_cast<TilemapCollider*>(this);
    return n;
}

bool TilemapCollider::RaycastNearest(Math::Vec2 origin, Math::Vec2 dir,
                                      float maxDistance,
                                      float& outDistance, Math::Vec2& outPoint,
                                      Math::Vec2& outNormal) const {
    if (!tilemap) return false;
    const auto hit = tilemap->RaycastGrid(origin, dir, maxDistance);
    if (!hit.hit) return false;
    outDistance = hit.distance;
    outPoint    = hit.point;
    outNormal   = hit.normal;
    return true;
}

} // namespace Fire2D
