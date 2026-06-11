#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Physics/Body2D.h"

namespace Fire2D {

class Tilemap;
class Collider;

// KinematicBody2D — game-code-driven body с collision-response. Аналог
// Godot CharacterBody2D / Unity Rigidbody2D{bodyType=Kinematic}.
//
// Что **делает**:
//   - Хранит velocity (Vec2).
//   - `MoveAndCollide(delta)` — двигает по delta, резолвит collision против
//     tilemap'а (если указан), возвращает `MoveResult`.
//   - `OnLateUpdate` авто-вызывает `MoveAndCollide(velocity * dt)` если
//     `autoMove == true` (default).
//
// Что **НЕ делает** (намеренно, это game logic):
//   - Gravity. Хочешь gravity — `body->velocity.y -= 25.0f * dt;` в OnUpdate.
//   - Verlet-integration. Default — простой Euler `velocity * dt`. Хочешь
//     Verlet — `autoMove = false` и MoveAndCollide руками.
//   - Ground-stick / coyote / jump-buffer / friction — все эти штуки
//     платформер-specific, пишутся в game-коде.
//
// Halfsize auto-detect: на `OnStart` смотрит sibling `BoxCollider` →
// halfSize. `CircleCollider` → halfSize = {radius, radius}. Иначе fallback
// {0.5, 0.5}. Можно override'ить вручную после `AddComponent`.
//
// Пример (platformer-овский player):
//   auto* body = AddComponent<KinematicBody2D>();
//   body->tilemap = level->GetTilemap();
//   // В OnUpdate:
//   body->velocity.x = Input::AxisX() * runSpeed;
//   if (!body->IsOnFloor()) body->velocity.y -= 25.0f * dt;   // gravity
//   if (body->IsOnFloor() && Input::IsKeyPressed(Key::Space)) body->velocity.y = 10.0f;
//   // Body сам подвинется в OnLateUpdate и сбросит velocity.y/x на ударе.
// `velocity`, `interpolation`, prev-snapshot для render-interp — наследуются
// из Body2D.
class FIRE2D_EXPORT KinematicBody2D : public Body2D {
public:
    // Collision context. Priority:
    //   1. Если `tilemap` set → MoveAABB через Tilemap (быстрый AABB-grid).
    //   2. Иначе → PhysicsWorld::SweepAABB против всех solid colliders
    //      (PolygonCollider chain'ы, Box/Circle, etc). Для slope-heavy игр
    //      без classic tile-grid.
    //   3. Если ни tilemap, ни Physics::Current() — just translate.
    Tilemap* tilemap = nullptr;

    // AABB half-size для collision. По умолч. {0.5, 0.5}; на `OnStart`
    // подтягивается из sibling BoxCollider/CircleCollider если есть.
    Math::Vec2 halfSize { 0.5f, 0.5f };

    // Авто-интеграция в `OnLateUpdate`. False — caller вызывает
    // `MoveAndCollide` сам (например, для Velocity Verlet или fixed step).
    bool autoMove = true;

    // Результат последнего `MoveAndCollide`. Используй `IsOnFloor` etc.
    struct MoveResult {
        Math::Vec2 position { 0.0f, 0.0f };
        bool hitX     = false;
        bool hitY     = false;
        bool grounded = false;   // удар Y снизу (нормаль пола, "стою на чём-то")
        bool ceiling  = false;   // удар Y сверху
    };
    MoveResult lastMove;

    // Сдвинуть на delta с collision-resolve. Применит результат к
    // `transform.position`. Возвращает (и кэширует в `lastMove`).
    MoveResult MoveAndCollide(Math::Vec2 delta);

    bool IsOnFloor()   const { return lastMove.grounded; }
    bool IsOnCeiling() const { return lastMove.ceiling;  }
    bool IsOnWall()    const { return lastMove.hitX;     }

    // Component lifecycle. autoMove двигает body в OnFixedUpdate с фиксированным
    // dt — это даёт детерминированное движение, совместимое с render-time
    // interpolation. Если хочется кастомный integration в OnUpdate / OnLateUpdate
    // — autoMove = false и MoveAndCollide вручную.
    //
    // OnAttach + RenderPosition/RotationOverride унаследованы из Body2D.
    void OnStart()  override;
    void OnFixedUpdate(float dt) override;
};

} // namespace Fire2D
