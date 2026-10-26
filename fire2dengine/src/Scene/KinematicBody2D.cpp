#include "Fire2D/Scene/KinematicBody2D.h"

#include "Fire2D/Math/Common.h"
#include "Fire2D/Physics/BoxCollider.h"
#include "Fire2D/Physics/CapsuleCollider.h"
#include "Fire2D/Physics/CircleCollider.h"
#include "Fire2D/Physics/Collider.h"
#include "Fire2D/Physics/PhysicsWorld.h"
#include "Fire2D/Scene/GameObject.h"

#include <cmath>

namespace Fire2D {

// OnAttach + RenderPosition/RotationOverride - унаследованы из Body2D.

void KinematicBody2D::OnStart() {
    if (!gameObject) return;
    // Auto-resolve shape если не задан явно. Берём ЛЮБОЙ sibling Collider
    // (Box/Circle/Capsule/Polygon) - dispatch по типу в MoveAndCollide.
    if (!shape) {
        shape = gameObject->GetComponent<Collider>();
    }
    // Initial lastMove.position для query'ев до первого Move.
    lastMove.position = gameObject->transform.position();
}

KinematicBody2D::MoveResult KinematicBody2D::MoveAndCollide(Math::Vec2 delta) {
    if (!gameObject) return lastMove;

    MoveResult r;
    auto* world = Physics::Current();
    if (!world) {
        // Нет физмира - простая трансляция.
        const Math::Vec2 pos2 = gameObject->transform.position();   // slice to XY
        r.position = pos2 + delta;
        gameObject->transform.SetPosition(r.position);   // Vec2 overload preserves z
        lastMove = r;
        return r;
    }

    // Sweep идёт вокруг shape-центра (transform + Collider::offset) - иначе
    // движение и trigger/overlap-проверки PhysicsWorld'а (WorldCenter)
    // расходились бы на offset.
    const Math::Vec2 shapeOffset = shape ? shape->offset : Math::Vec2{ 0.0f, 0.0f };
    const Math::Vec2 pos2 = gameObject->transform.position();   // slice to XY
    const Math::Vec2 from = pos2 + shapeOffset;

    // Self-ignore: не push'аться от собственного hitbox'а.
    auto* selfCollider = shape ? shape : gameObject->GetComponent<Collider>();

    // Floor snap активен только если тело было на полу в прошлом Move -
    // иначе прыжки/падения липли бы к платформам при пролёте мимо.
    const float snap = lastMove.grounded ? floorSnapLength : 0.0f;

    const bool ignoreOW = EffectiveIgnoreOneWay();

    PhysicsWorld::SweepAABBHit hit;
    if (auto* cap = dynamic_cast<CapsuleCollider*>(shape)) {
        hit = world->SweepCapsule(from, cap->WorldRadius(),
                                   cap->WorldHalfHeight(), delta,
                                   selfCollider, /*hitTriggers=*/false, snap,
                                   maxFloorAngle, ignoreOW);
    } else if (auto* circle = dynamic_cast<CircleCollider*>(shape)) {
        // Circle = capsule-круг (halfHeight == radius).
        const float rad = circle->EffectiveRadius();
        hit = world->SweepCapsule(from, rad, rad, delta,
                                   selfCollider, /*hitTriggers=*/false, snap,
                                   maxFloorAngle, ignoreOW);
    } else {
        Math::Vec2 hs = halfSize;
        if (auto* box = dynamic_cast<BoxCollider*>(shape)) {
            hs = box->WorldHalfSize();
        } else if (shape) {
            const Rect b = shape->GetBounds();
            hs = { b.width * 0.5f, b.height * 0.5f };
        }
        hit = world->SweepAABB(from, hs, delta,
                               selfCollider, /*hitTriggers=*/false, ignoreOW);
    }

    r.position    = hit.position - shapeOffset;
    r.floorNormal = hit.floorNormal;
    r.grounded    = hit.grounded;
    r.ceiling     = hit.ceiling;
    r.hitX        = hit.hitWall;
    r.hitY        = hit.grounded || hit.ceiling;

    gameObject->transform.SetPosition(r.position);
    lastMove = r;
    return r;
}

float KinematicBody2D::GetFloorAngle() const {
    // Угол между нормалью пола и up-вектором: acos(ny). floorNormal -
    // единичная (нормали контактов нормализованы генераторами).
    const float ny = Math::Clamp(lastMove.floorNormal.y, -1.0f, 1.0f);
    return std::acos(ny);
}

void KinematicBody2D::DropThroughOneWay(float duration) {
    m_DropThrough       = true;
    m_DropThroughGrace  = (duration > 0.0f) ? duration : dropThroughDuration;
    // Якорь смещения = текущая Y. Каждый вызов пере-якорит: тап → одна
    // платформа (release после спуска на clearance), зажатый каждый кадр →
    // якорь следует за телом, release не наступает → сквозь все.
    if (gameObject) m_DropThroughStartY = gameObject->transform.position().y;
}

void KinematicBody2D::UpdateDropThrough(float dt) {
    if (!m_DropThrough || !gameObject) return;
    // clearance > one-way slop (0.05): опустившись на это ниже старта, тело
    // гарантированно вне catch-band платформы (refBottom < top-slop), и
    // re-catch невозможен независимо от гравитации.
    constexpr float kDropClearance = 0.12f;
    if (m_DropThroughGrace > 0.0f) m_DropThroughGrace -= dt;
    const float dropped = m_DropThroughStartY - gameObject->transform.position().y;
    // Снимаем когда: (а) ушли ниже на clearance (норм. падение - быстро;
    // слабая гравитация - дольше, но всё равно сработает), ИЛИ (б) grace
    // истёк И тело НЕ падает (velocity.y >= 0: заблокировано снизу/вверх -
    // провалиться не сможет, иначе вечный игнор).
    if (dropped > kDropClearance ||
        (m_DropThroughGrace <= 0.0f && velocity.y >= 0.0f)) {
        m_DropThrough = false;
    }
}

void KinematicBody2D::OnFixedUpdate(float dt) {
    // Snapshot prev = current world РАНО (до движения этого step'а).
    // Render будет лерпить между этой prev и cur (post-move).
    SnapshotPreStep();

    // Ручное изменение ignoreOneWay между кадрами отменяет drop-through-окно:
    // ручной флаг становится главным.
    if (ignoreOneWay != m_PrevIgnoreOneWay) m_DropThrough = false;
    m_PrevIgnoreOneWay = ignoreOneWay;

    if (!autoMove) {
        // autoMove=false: тело двигает game-code (MoveAndCollide вручную).
        // Release по смещению работает по фактической позиции - корректно
        // при любом числе fixed-step'ов на кадр. Для ручной интеграции
        // надёжнее править ignoreOneWay напрямую (полный контроль).
        UpdateDropThrough(dt);
        return;
    }
    // dt здесь - m_FixedStep (детерминированный, обычно 1/60). Не клампим,
    // потому что engine уже гарантирует разумную верхнюю границу.
    MoveAndCollide(velocity * dt);   // читает EffectiveIgnoreOneWay()
    // Стандартная collision-response: на ударе обнуляем компоненту скорости.
    if (lastMove.hitX) velocity.x = 0.0f;
    if (lastMove.hitY) velocity.y = 0.0f;
    // Обновляем drop-through ПОСЛЕ move'а (текущий кадр использовал его).
    UpdateDropThrough(dt);
}

} // namespace Fire2D
