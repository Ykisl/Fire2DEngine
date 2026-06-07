#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Scene/Component.h"

namespace Fire2D {

// Rigidbody2D — компонент физического тела. PhysicsWorld::Step:
//   1. integrate forces  →  velocity (gravity + applied)
//   2. velocity          →  transform.position
//   3. collision detect через broadphase + narrowphase (Contact)
//   4. resolve collisions (position correction + impulse по normal)
//
// Без Rigidbody2D collider считается **static** — он участвует в triggers
// и блокирует dynamic-объекты, но сам не двигается.
//
// V1 НЕ реализовано (для разумной первой версии):
//   - angular dynamics (rotation от сил, momentum of inertia)
//   - tangential friction impulse
//   - joints / constraints
//   - continuous collision detection (CCD)
//
// Это можно добавить позже без break compat — Rigidbody2D расширим
// новыми полями + PhysicsWorld step добавит соответствующие фазы.
class FIRE2D_EXPORT Rigidbody2D : public Component {
public:
    // --- Линейная динамика --------------------------------------------------
    Math::Vec2 velocity   { 0.0f, 0.0f };
    float      mass       = 1.0f;       // > 0; для kinematic используй isKinematic
    float      linearDrag = 0.0f;       // velocity *= (1 - drag*dt) каждый шаг

    // --- Силы / гравитация ---------------------------------------------------
    Math::Vec2 gravity    { 0.0f, -9.81f };
    bool       useGravity = true;

    // --- Свойства контакта ---------------------------------------------------
    // restitution (0..1): 0 = inelastic (без bounce), 1 = perfectly elastic.
    // Берётся минимум двух тел в паре (как Unity Physics Materials).
    float      restitution = 0.0f;

    // --- Modes ---------------------------------------------------------------
    // isKinematic = true → тело двигается только пользовательским кодом
    // (transform.SetPosition или velocity), но gravity/forces не действуют.
    // Используется для player'ов / лифтов / movable platforms.
    bool isKinematic = false;

    // --- Apply forces --------------------------------------------------------
    // Аккумулируется до конца текущего FixedStep, потом velocity += force/mass*dt.
    void ApplyForce(Math::Vec2 force)   { m_AccumForce += force; }
    // Мгновенное изменение velocity, эквивалентно velocity += impulse/mass.
    void ApplyImpulse(Math::Vec2 impulse) {
        if (mass > 0.0f) velocity += impulse * (1.0f / mass);
    }

    // Internal (читаем/чистим в PhysicsWorld::Step):
    Math::Vec2& AccumForce()       { return m_AccumForce; }
    const Math::Vec2& AccumForce() const { return m_AccumForce; }
    void  ClearAccumForce()        { m_AccumForce = { 0.0f, 0.0f }; }

    // Inverse mass — convenience для resolve (static = inf mass = invMass 0).
    float InvMass() const { return mass > 0.0f && !isKinematic ? 1.0f / mass : 0.0f; }

private:
    Math::Vec2 m_AccumForce { 0.0f, 0.0f };
};

} // namespace Fire2D
