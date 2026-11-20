#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Physics/Collider.h"
#include "Fire2D/Physics/ICompositeCollider.h"

namespace Fire2D {

class Tilemap;

// TilemapCollider - представляет solid-тайлы Tilemap'а в PhysicsWorld
// (Unity-equivalent TilemapCollider2D). Добавляется компонентом НА сам
// Tilemap (Tilemap - GameObject):
//
//   auto* map = Instantiate<Tilemap>(tileset);
//   map->AddComponent<TilemapCollider>();
//
// После этого тайлы видны для:
//   - PhysicsWorld::SweepAABB / SweepCapsule (KinematicBody2D работает
//     против тайлов БЕЗ специального Tilemap-поля)
//   - Overlap*-запросов (через GetBounds + per-tile narrowphase)
//   - Raycast / RaycastAll (grid-DDA, Tilemap::RaycastGrid)
//
// Контактная геометрия (per-tile manifolds, internal-edge filtering,
// deep-embedding escape) живёт в Tilemap::CollectAABBContacts /
// CollectCapsuleContacts / RaycastGrid - этот класс только адаптирует её
// под ICompositeCollider-интерфейс Physics-модуля.
//
// v1 ограничения:
//   - Tilemap transform: учитывается только translation (тайлы не вращаются)
class FIRE2D_EXPORT TilemapCollider : public Collider,
                                       public ICompositeCollider {
public:
    // Один на тайлмап: второй удвоил бы контакты (Unity [DisallowMultipleComponent]).
    using DisallowMultipleComponent = TilemapCollider;

    TilemapCollider() {
        // Тайлы - solid поверхность мира, не триггер.
        isTrigger = false;
    }

    // Авто-resolve на attach: gameObject IS Tilemap (компонент добавляется
    // на сам Tilemap GameObject). Можно задать вручную для нестандартного
    // setup'а (collider живёт на другом объекте).
    Tilemap* tilemap = nullptr;

    void OnAttach() override;

    // Объединённый AABB занятых chunk'ов (для broadphase). Пустая карта -
    // нулевой Rect в origin.
    Rect GetBounds() const override;

    // --- ICompositeCollider --------------------------------------------------
    int ContactsVsAABB(Math::Vec2 center, Math::Vec2 halfSize,
                        Contact* out, int maxOut,
                        float oneWayRefBottom = -3.4e38f) const override;
    int ContactsVsCapsule(Math::Vec2 center, float radius, float halfHeight,
                           Contact* out, int maxOut,
                           float oneWayRefBottom = -3.4e38f) const override;
    int ContactsVsConvex(const Math::Vec2* worldVerts, int count,
                          Contact* out, int maxOut) const override;
    bool RaycastNearest(Math::Vec2 origin, Math::Vec2 dir, float maxDistance,
                         float& outDistance, Math::Vec2& outPoint,
                         Math::Vec2& outNormal) const override;
};

} // namespace Fire2D
