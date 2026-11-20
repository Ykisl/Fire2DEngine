#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Quat.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Physics/BodyInterpolation.h"
#include "Fire2D/Scene/Component.h"

namespace Fire2D {

// Body2D - общий базовый класс для 2D-телесных компонентов: `Rigidbody2D`
// (дин. физика с forces/gravity) и `KinematicBody2D` (game-driven с
// MoveAndCollide). Содержит state и логику которые им общи:
//
//   • `velocity` - линейная скорость в world units per second.
//   • `interpolation` (BodyInterpolation enum) - Unity-style опция render-time
//     interpolation между snapshot'нутыми prev и current world transform.
//   • prev_world snapshot (`m_PrevPos` / `m_PrevRot`) + `SnapshotPreStep()`.
//     Body-specific update'ы (PhysicsWorld::Step для Rigidbody, OnFixedUpdate
//     для Kinematic) зовут SnapshotPreStep перед движением, чтобы render-lerp
//     имел корректную prev-точку.
//   • `RenderPositionOverride` / `RenderRotationOverride` - virtual из
//     Component, возвращают lerp(prev, cur, alpha) если interpolation ==
//     Interpolate. `GameObject::RenderPosition(alpha)` собирает result через
//     polymorphic dispatch, Scene::Render использует для SpriteBatch'а.
//
// **Подклассы не должны переопределять RenderPositionOverride / OnAttach** -
// дефолтная импл подходит. Если очень нужно - вызывайте Body2D::OnAttach()
// в начале своего override'а чтобы initial snapshot не потерять.
class FIRE2D_EXPORT Body2D : public Component {
public:
    // Одно тело на объект: Rigidbody2D и KinematicBody2D - и друг с другом
    // (оба двигают transform) (Unity [DisallowMultipleComponent]).
    using DisallowMultipleComponent = Body2D;

    // Текущая скорость в мировых единицах в секунду.
    Math::Vec2 velocity { 0.0f, 0.0f };

    // Render-time interpolation mode. Default = None (как Unity Rigidbody2D -
    // нужен явный intent). Set Interpolate для smooth motion при variance
    // display refresh, ценой 1-step input lag.
    BodyInterpolation interpolation = BodyInterpolation::None;

    // Initial snapshot prev = current world. Без этого первый рендер
    // (если interpolation = Interpolate) лерпил бы из дефолта (0,0) к
    // spawn-позиции.
    void OnAttach() override;

    // Cascade: при SetActive(true) пересоздаём prev-snapshot чтобы render-
    // interpolation не лерпил из устаревшей позиции (объект мог быть
    // teleport'нут пока был inactive). Coliders регистрируются/удаляются из
    // PhysicsWorld через свой собственный OnHierarchyActivityChanged; physics-
    // dispatch уже использует Collider'ов для поиска RB, поэтому тут отдельной
    // register/unregister логики нет.
    void OnHierarchyActivityChanged(bool nowActive) override;

    // Сохранить current world position/rotation как новую prev-точку. Зовут
    // body-specific update'ы перед движением:
    //   • Rigidbody2D - PhysicsWorld::Step вызывает в начале каждого fixed step'а.
    //   • KinematicBody2D - само вызывает в начале OnFixedUpdate'а.
    void SnapshotPreStep();

    // Render-time interpolation overrides (Component virtuals). Возвращают
    // lerp/slerp(prev_world, current_world, alpha) если interpolation ==
    // Interpolate. Position - linear lerp; rotation - Quat Slerp (даёт корректный
    // shortest-arc даже когда prev/cur ушли далеко по углу).
    bool RenderPositionOverride(float alpha, Math::Vec2& out) const override;
    bool RenderRotationOverride(float alpha, Math::Quat& out) const override;

protected:
    Math::Vec2 m_PrevPos { 0.0f, 0.0f };
    Math::Quat m_PrevRot = Math::Quat::Identity();
};

} // namespace Fire2D
