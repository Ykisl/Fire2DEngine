#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Physics/Contact.h"

namespace Fire2D {

// ICompositeCollider - коллайдер, представляющий МНОЖЕСТВО примитивов
// (tile grid, chunked terrain, heightmap). PhysicsWorld не знает его
// внутренностей - composite сам генерит контакты против движущихся шейпов.
//
// Реализуется ВМЕСТЕ с Collider (multiple inheritance):
//   class TilemapCollider : public Collider, public ICompositeCollider {...};
// Sweep-queries в PhysicsWorld проверяют dynamic_cast<ICompositeCollider*>
// и зовут Contacts* вместо стандартного narrowphase-dispatch'а по типу.
//
// Это инверсия зависимости: Physics-модуль НЕ include'ит Tilemap - tile-grid
// контактная геометрия живёт в Tilemap-модуле, который знает оба мира.
class FIRE2D_EXPORT ICompositeCollider {
public:
    virtual ~ICompositeCollider() = default;

    // Контакты против движущегося AABB (center, halfSize). Пишет до maxOut
    // контактов в out, возвращает их количество.
    //
    // Convention как у narrowphase: normal a→b (от движущегося шейпа К
    // surface), penetration > 0 = глубина overlap'а. out[i].a = nullptr
    // (синтетический движущийся шейп), out[i].b - сам composite collider.
    //
    // Реализация ОБЯЗАНА фильтровать internal edges (стыки соседних
    // примитивов не должны давать фантомных normals поперёк непрерывной
    // поверхности) - caller'ы полагаются на чистые контакты.
    // oneWayRefBottom - Y нижней грани тела в НАЧАЛЕ move'а: one-way
    // примитивы (jump-through платформы) дают контакт только если тело
    // пришло сверху (refBottom >= верх). Default -FLT_MAX = "не сверху" =
    // one-way пропускаются (Overlap/CCD). Drop-through: caller передаёт
    // -FLT_MAX чтобы провалиться сквозь.
    virtual int ContactsVsAABB(Math::Vec2 center, Math::Vec2 halfSize,
                                Contact* out, int maxOut,
                                float oneWayRefBottom = -3.4e38f) const = 0;

    // Контакты против vertical capsule (radius + halfHeight, см.
    // CapsuleCollider). Те же conventions. Помимо internal-edge фильтра,
    // реализация выполняет deep-embedding escape (центр cap'а внутри
    // примитива → контакт к ближайшей открытой грани).
    // oneWayRefBottom - см. ContactsVsAABB.
    virtual int ContactsVsCapsule(Math::Vec2 center, float radius, float halfHeight,
                                   Contact* out, int maxOut,
                                   float oneWayRefBottom = -3.4e38f) const = 0;

    // Контакты против произвольного выпуклого полигона в world-space
    // (динамические Box/Polygon тела решателя). Те же conventions: normal
    // a→b (от полигона К composite), internal-edge filtering обязателен
    // (бокс, скользящий по ряду тайлов, не должен ловить фантомные боковые
    // контакты на швах).
    virtual int ContactsVsConvex(const Math::Vec2* worldVerts, int count,
                                  Contact* out, int maxOut) const = 0;

    // Ближайший hit луча против composite-геометрии. dir - unit, world
    // space. Возвращает true и заполняет out*-параметры:
    //   outDistance - t вдоль луча (<= maxDistance)
    //   outPoint    - точка попадания
    //   outNormal   - unit normal поверхности НАРУЖУ solid'а
    // Луч, стартующий внутри solid-области, обязан вернуть hit на t=0 с
    // normal = -dir (LOS-semantics: изнутри стены всё перекрыто).
    // Collider/gameObject в RaycastHit заполняет caller (PhysicsWorld).
    virtual bool RaycastNearest(Math::Vec2 origin, Math::Vec2 dir,
                                 float maxDistance,
                                 float& outDistance, Math::Vec2& outPoint,
                                 Math::Vec2& outNormal) const = 0;
};

} // namespace Fire2D
