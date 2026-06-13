#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Physics/Body2D.h"

namespace Fire2D {

class Collider;

// KinematicBody2D — game-code-driven body с collision-response. Аналог
// Godot CharacterBody2D / Unity Rigidbody2D{bodyType=Kinematic}.
//
// Что **делает**:
//   - Хранит velocity (Vec2).
//   - `MoveAndCollide(delta)` — двигает по delta, резолвит collision против
//     solid-коллайдеров PhysicsWorld'а, возвращает `MoveResult`.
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
// **Единый collision-путь — PhysicsWorld.** Body не знает про Tilemap:
// тайлы участвуют через `TilemapCollider` (добавь его на Tilemap GameObject),
// polygon-террейн — через PolygonCollider, и т.д. Sweep сам диспатчит:
//   - CapsuleCollider / CircleCollider shape → PhysicsWorld::SweepCapsule
//     (скруглённая подошва: corner-climb, стабильное стояние на краю уступа)
//   - BoxCollider / legacy halfSize → PhysicsWorld::SweepAABB
//
// Collider auto-detect: на `OnStart` смотрит sibling Collider (любого типа).
// Можно присвоить `shape` явно ДО OnStart (в OnInit) - auto-detect
// skip'ается. Если ни ручного assign'а, ни sibling'а - fallback на legacy
// `halfSize` AABB. `Collider::offset` учитывается (sweep идёт вокруг
// transform.position() + shape->offset).
//
// Пример (platformer-овский player с capsule):
//   // В сцене: map->AddComponent<TilemapCollider>();
//   auto* col = AddComponent<CapsuleCollider>();
//   col->radius = 0.3f; col->halfHeight = 0.5f;
//   auto* body = AddComponent<KinematicBody2D>();
//   // body->shape auto-detects col на OnStart.
//   // В OnUpdate:
//   body->velocity.x = Input::AxisX() * runSpeed;
//   if (!body->IsOnFloor()) body->velocity.y -= 25.0f * dt;   // gravity
//   if (body->IsOnFloor() && Input::IsKeyPressed(Key::Space)) body->velocity.y = 10.0f;
//
// `velocity`, `interpolation`, prev-snapshot для render-interp - наследуются
// из Body2D. Default interpolation = Interpolate (в отличие от Rigidbody2D):
// kinematic body двигается в OnFixedUpdate, и без render-lerp'а спрайт
// видимо дрожит на display rate некратном fixed rate. Отключение:
// `body->interpolation = BodyInterpolation::None;`.
class FIRE2D_EXPORT KinematicBody2D : public Body2D {
public:
    KinematicBody2D() { interpolation = BodyInterpolation::Interpolate; }

    // Collider shape для collision. Если null - auto-detects sibling Collider
    // на OnStart. Можно присвоить явно (в OnInit) чтобы override auto-detect.
    // Поддерживается Box/Circle/Capsule (см. class comment).
    Collider* shape = nullptr;

    // Legacy AABB half-size. Используется только если `shape == nullptr`
    // после OnStart (нет sibling collider'а и ничего не assigned). Default
    // {0.5, 0.5}; можно set руками если нужен sweep без collider component'а.
    Math::Vec2 halfSize { 0.5f, 0.5f };

    // Авто-интеграция в `OnLateUpdate`. False — caller вызывает
    // `MoveAndCollide` сам (например, для Velocity Verlet или fixed step).
    bool autoMove = true;

    // Floor snap (Godot floor_snap_length): когда тело БЫЛО на полу и
    // движется вниз/горизонтально, оно прилипает к поверхности в пределах
    // этой дистанции - спуск по склонам без отрыва и мерцания IsOnFloor.
    // Применяется только для Capsule/Circle shape (SweepCapsule путь).
    // 0 = выключено.
    //
    // Дефолт 0.4: при сходе с угла плато на 45°-склон вертикальный зазор в
    // момент отрыва ~ radius*cos45 (свисание с угла) + vx*dt - для radius
    // 0.3 и скорости 7 на 60 FPS это ~0.33. Если тело крупнее/быстрее -
    // увеличь, иначе спуск с плато на склон будет с коротким отрывом.
    float floorSnapLength = 0.4f;

    // Максимальный угол поверхности от горизонтали (радианы), который
    // считается ПОЛОМ - Godot floor_max_angle / Unity slopeLimit. Default
    // 45°: tile-slope'ы 45° и 22.5° - пол (стоится, IsOnFloor). Поверхности
    // круче - тело сползает: no grounded (gravity game-кода продолжает
    // действовать), no floor-вертикализация. Применяется только для
    // Capsule/Circle shape (SweepCapsule путь); AABB-контакты осевые.
    float maxFloorAngle = 0.78539816f;

    // One-way (jump-through) платформы: тело приземляется/стоит на их
    // верхней грани, но проходит сквозь снизу/с боков - АВТОМАТИЧЕСКИ, без
    // game-кода (движок различает по позиции на старте кадра).
    //
    // Drop-through (провалиться сквозь, типично down+jump) - два способа:
    //   1. DropThroughOneWay() - провалиться сквозь one-way под телом.
    //      Игнор держится, пока тело не опустится ниже стартовой позиции
    //      на clearance (release ПО СМЕЩЕНИЮ, не по времени - не зависит
    //      от гравитации). Один вызов (тап) → одна платформа; вызов каждый
    //      кадр (зажатый down) → проваливается сквозь все. Удобный путь.
    //   2. ignoreOneWay = true - ПОЛНЫЙ ручной контроль (тело всегда
    //      игнорит one-way пока флаг true). При ИЗМЕНЕНИИ значения флага
    //      между кадрами внутреннее drop-through-окно сбрасывается -
    //      ручной флаг становится главным.
    // Effective ignore = ignoreOneWay || (drop-through активен).
    bool ignoreOneWay = false;

    // Grace (сек) перед авто-отменой drop-through, ЕСЛИ тело не может
    // опуститься (velocity.y >= 0: упёрлось в solid снизу / отскок) -
    // защита от вечного игнора. При активном падении окно держится до
    // фактического смещения вниз (gravity-independent), grace не при чём.
    float dropThroughDuration = 0.12f;

    // Результат последнего `MoveAndCollide`. Используй `IsOnFloor` etc.
    struct MoveResult {
        Math::Vec2 position { 0.0f, 0.0f };
        // Нормаль опоры (поверхность→тело), валидна при grounded. Для
        // склонов/углов - настоящая (не вертикализованная): наклон спрайта,
        // проекция velocity на пол. На AABB-пути всегда (0,1).
        Math::Vec2 floorNormal { 0.0f, 1.0f };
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

    // Нормаль пола из последнего Move (валидна при IsOnFloor).
    Math::Vec2 GetFloorNormal() const { return lastMove.floorNormal; }

    // Угол пола от горизонтали в радианах (0 = ровный пол, ~0.785 = 45°).
    // Валиден при IsOnFloor.
    float GetFloorAngle() const;

    // Провалиться сквозь one-way платформу: взводит внутреннее окно, в
    // течение которого one-way тайлы игнорируются. Типично вызывается на
    // down+jump. duration <= 0 → использует dropThroughDuration.
    void DropThroughOneWay(float duration = -1.0f);

    // Component lifecycle. autoMove двигает body в OnFixedUpdate с фиксированным
    // dt — это даёт детерминированное движение, совместимое с render-time
    // interpolation. Если хочется кастомный integration в OnUpdate / OnLateUpdate
    // — autoMove = false и MoveAndCollide вручную.
    //
    // OnAttach + RenderPosition/RotationOverride унаследованы из Body2D.
    void OnStart()  override;
    void OnFixedUpdate(float dt) override;

private:
    // Drop-through: окно игнора one-way. m_DropThrough активно после
    // DropThroughOneWay; снимается когда тело опустилось на clearance ниже
    // m_DropThroughStartY (release по смещению) ИЛИ grace истёк и тело не
    // падает. prev-значение ignoreOneWay для детекта ручного изменения.
    bool  m_DropThrough        = false;
    float m_DropThroughStartY  = 0.0f;
    float m_DropThroughGrace   = 0.0f;
    bool  m_PrevIgnoreOneWay   = false;

    // Effective ignore для текущего move'а (ручной флаг ИЛИ drop-through).
    bool EffectiveIgnoreOneWay() const { return ignoreOneWay || m_DropThrough; }

    // Обновить состояние drop-through после move'а (release по смещению).
    void UpdateDropThrough(float dt);
};

} // namespace Fire2D
