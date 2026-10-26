#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Rect.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Scene/Component.h"
#include "Fire2D/Scene/GameObject.h"

#include <cmath>

namespace Fire2D {
using namespace Math;

// Collider - базовый компонент для обнаружения столкновений.
// Наследники: CircleCollider, BoxCollider.
//
// Семантика isTrigger в v1: флаг носит чисто семантический характер.
// События OnTriggerEnter/Stay/Exit вызываются у GameObject'а независимо
// от того, trigger или нет. Когда появятся Rigidbody и физ-отклик -
// isTrigger будет отличать "пройти сквозь" от "толкнуть".
class FIRE2D_EXPORT Collider : public Component {
public:
    bool  isTrigger = true;
    Vec2  offset    = { 0.0f, 0.0f }; // локальный offset от transform объекта
    // Surface friction coefficient (Coulomb). Применяется в resolve как
    // combined μ = sqrt(μA * μB) для пары - поэтому 0 у любой стороны
    // отключает трение в этом контакте. Default 0.4 - разумно для бытовых
    // surfaces. Static тела тоже несут это поле (трение это свойство
    // поверхности, не тела).
    float friction  = 0.4f;

    // World AABB - используется для broadphase и Overlap-запросов.
    virtual Rect GetBounds() const = 0;

    // Мировая позиция центра коллайдера (offset с учётом поворота объекта).
    Vec2 WorldCenter() const {
        const Vec2  pos = gameObject->transform.position();
        const float r   = gameObject->transform.Rotation2D();
        const float c   = std::cos(r), s = std::sin(r);
        return { pos.x + c*offset.x - s*offset.y,
                 pos.y + s*offset.x + c*offset.y };
    }

    // Регистрация в PhysicsWorld активной сцены - но ТОЛЬКО если GameObject
    // активен в иерархии. На inactive объекте register дождётся cascade.
    void OnAttach() override;
    ~Collider() override;

    // Cascade-реакция на SetActive: register'ит / unregister'ит коллайдер в
    // PhysicsWorld в зависимости от nowActive. Когда GameObject (или предок)
    // отключается - коллайдер физически уходит из PhysicsWorld'а: query'и
    // (Raycast/Overlap), narrow/broadphase, события - перестают его видеть.
    // Idempotent (флаг m_PhysicsRegistered).
    void OnHierarchyActivityChanged(bool nowActive) override;

protected:
    bool m_PhysicsRegistered = false;
};

} // namespace Fire2D
