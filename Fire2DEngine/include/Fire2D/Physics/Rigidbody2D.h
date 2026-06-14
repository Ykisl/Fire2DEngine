#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Physics/Body2D.h"

namespace Fire2D {

// Rigidbody2D - компонент физического тела. PhysicsWorld::Step:
//   1. Integrate forces  →  linear + angular velocity
//   2. Integrate velocity →  transform.position + rotation
//   3. Collision detect через broadphase + narrowphase (Contact)
//   4. Resolve collisions (position correction + normal impulse + friction
//      impulse с torque-вкладом)
//
// Без Rigidbody2D collider считается **static** - он участвует в triggers
// и блокирует dynamic-объекты, но сам не двигается.
//
// V1.1 реализовано: angular dynamics (rotation от off-center impulse),
// tangent friction (Coulomb, μ = sqrt(μA * μB) - см. Collider::friction),
// torque accumulator, ApplyImpulseAt.
//
// Inertia: по умолчанию `inertia = 0` - sentinel "auto-compute from
// sibling collider" (CircleCollider: ½mr², BoxCollider: m(w²+h²)/12).
// Переопредели вручную после создания тела для специальных случаев.
//
// `velocity`, `interpolation`, prev-snapshot для render-interp - наследуются
// из Body2D.
class FIRE2D_EXPORT Rigidbody2D : public Body2D {
public:
    // --- Линейная динамика --------------------------------------------------
    float      mass       = 1.0f;       // > 0; для kinematic используй isKinematic
    float      linearDrag = 0.0f;       // velocity *= (1 - drag*dt) каждый шаг

    // --- Угловая динамика ---------------------------------------------------
    float      angularVelocity = 0.0f;  // рад/с
    // Moment of inertia (kg·m² в 2D - скаляр). 0 = auto-compute из sibling
    // Collider при первом Step (см. RecomputeInertia). Установи вручную
    // если нужен custom (например, тяжёлая база у character'а).
    float      inertia         = 0.0f;
    float      angularDrag     = 0.0f;  // angularVelocity *= (1 - drag*dt)

    // --- Силы / гравитация --------------------------------------------------
    Math::Vec2 gravity    { 0.0f, -9.81f };
    bool       useGravity = true;

    // --- Свойства контакта --------------------------------------------------
    // restitution (0..1): 0 = inelastic, 1 = perfectly elastic.
    // Berётся min двух тел в паре (Unity-style PhysicsMaterial.Bounce).
    float      restitution = 0.0f;

    // --- Modes --------------------------------------------------------------
    // isKinematic = true → тело двигается только пользовательским кодом
    // (transform.SetPosition или velocity), но gravity/forces не действуют.
    bool isKinematic = false;

    // --- CCD ----------------------------------------------------------------
    // useCCD = true - Continuous Collision Detection. Вместо teleport'а
    // `pos += vel*dt` тело sweep'ится вдоль delta'ы и блокируется на первом
    // hit'е (TOI), потом bounce'ается по restitution и продолжает оставшееся
    // время. Защищает от tunneling'а: пуля летящая 100 м/с не пройдёт сквозь
    // 0.5м стену между fixed-step'ами.
    //
    // Использовать для bullets / fast projectiles / тонких пластин. Цена:
    // 4× iter + broadphase query на CCD-тело. НЕ для всех bodies (overkill,
    // обычные тела двигаются медленнее halfSize'а за кадр - tunneling
    // невозможен).
    //
    // CCD работает против static colliders (полно-honest TOI через slab
    // method для AABB-AABB). Полигоны/circles аппроксимируются их
    // GetBounds() - теряется точность на диагональных углах, но catches
    // 95% случаев "пуля сквозь стену". Dynamic-dynamic CCD НЕ реализован -
    // если CCD-body не задело static, дальше идёт обычный resolve pass
    // (где он может встретить динамическое тело).
    bool  useCCD       = false;
    // Минимальная скорость, ниже которой CCD путь не активируется
    // (slow bodies → normal integrate, дешевле). По умолчанию 0 - всегда
    // sweep если useCCD=true.
    float ccdMinSpeed  = 0.0f;

    // --- Apply forces -------------------------------------------------------
    // Аккумулируется до конца текущего FixedStep, потом velocity += force/mass*dt.
    void ApplyForce(Math::Vec2 force)   { m_AccumForce += force; }
    void ApplyTorque(float torque)      { m_AccumTorque += torque; }

    // Мгновенное изменение velocity (в центре масс).
    void ApplyImpulse(Math::Vec2 impulse) {
        if (mass > 0.0f && !isKinematic) velocity += impulse * (1.0f / mass);
    }

    // Off-center impulse: пушит линейно + закручивает. worldPoint - мировая
    // точка приложения; вектор плеча r = worldPoint - centerOfMass.
    // torque = cross_2d(r, impulse).
    void ApplyImpulseAt(Math::Vec2 impulse, Math::Vec2 worldPoint);

    // Recompute inertia из sibling-collider'а (CircleCollider / BoxCollider).
    // Вызывается автоматически PhysicsWorld'ом если inertia == 0.
    // Можно вызвать вручную после изменения mass/радиуса коллайдера.
    void RecomputeInertia();

    // --- Internal -----------------------------------------------------------
    Math::Vec2& AccumForce()             { return m_AccumForce; }
    const Math::Vec2& AccumForce() const { return m_AccumForce; }
    float& AccumTorque()                 { return m_AccumTorque; }
    float  AccumTorque() const           { return m_AccumTorque; }
    void ClearAccumulators()             { m_AccumForce = { 0.0f, 0.0f }; m_AccumTorque = 0.0f; }

    // Inverse mass / inertia - convenience для resolve (static = inf = inv 0).
    float InvMass()    const { return mass > 0.0f && !isKinematic ? 1.0f / mass : 0.0f; }
    float InvInertia() const { return inertia > 0.0f && !isKinematic ? 1.0f / inertia : 0.0f; }

private:
    Math::Vec2 m_AccumForce  { 0.0f, 0.0f };
    float      m_AccumTorque = 0.0f;
};

} // namespace Fire2D
