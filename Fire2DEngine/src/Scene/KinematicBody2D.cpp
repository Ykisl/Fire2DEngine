#include "Fire2D/Scene/KinematicBody2D.h"

#include "Fire2D/Physics/BoxCollider.h"
#include "Fire2D/Physics/CircleCollider.h"
#include "Fire2D/Physics/Collider.h"
#include "Fire2D/Physics/PhysicsWorld.h"
#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/Tilemap/Tilemap.h"

namespace Fire2D {

// OnAttach + RenderPosition/RotationOverride — унаследованы из Body2D.

void KinematicBody2D::OnStart() {
    if (!gameObject) return;
    // Auto-resolve halfSize из sibling-collider'а. Box приоритетнее
    // (AABB прямо), circle — bounding box на (radius, radius).
    if (auto* box = gameObject->GetComponent<BoxCollider>()) {
        halfSize = box->WorldHalfSize();
    } else if (auto* circle = gameObject->GetComponent<CircleCollider>()) {
        halfSize = { circle->radius, circle->radius };
    }
    // Initial lastMove.position для query'ев до первого Move.
    lastMove.position = gameObject->transform.position();
}

KinematicBody2D::MoveResult KinematicBody2D::MoveAndCollide(Math::Vec2 delta) {
    if (!gameObject) return lastMove;

    const Math::Vec2 from = gameObject->transform.position();

    MoveResult r;
    if (tilemap) {
        // Path 1: AABB-grid через Tilemap (быстрый, без полигонов).
        const auto tr = tilemap->MoveAABB(from, halfSize, delta);
        r.position = tr.position;
        r.hitX     = tr.hitX;
        r.hitY     = tr.hitY;
        r.grounded = tr.grounded;
        r.ceiling  = tr.ceiling;
    } else if (auto* world = Physics::Current()) {
        // Path 2: против всех solid PolygonCollider/Box/Circle. Для slope-
        // heavy уровней без tilemap. Игнорируем sibling collider того же
        // GameObject'а — иначе body будет push'аться от своего же hitbox'а.
        // GetComponent теперь Unity-style (dynamic_cast match) — находит
        // BoxCollider/Circle/Polygon как Collider*.
        auto* selfCollider = gameObject->GetComponent<Collider>();
        const auto hit = world->SweepAABB(from, halfSize, delta,
                                          selfCollider, /*hitTriggers=*/false);
        r.position = hit.position;
        // У SweepAABB normal — surface normal в сторону body. grounded/etc
        // уже расчитаны по angle thresholds.
        r.grounded = hit.grounded;
        r.ceiling  = hit.ceiling;
        r.hitX     = hit.hitWall;
        // hitY: вертикальная collision если поверхность горизонтальная.
        r.hitY     = hit.grounded || hit.ceiling;
    } else {
        // Path 3: нет ни tilemap, ни world — простая трансляция.
        r.position = from + delta;
    }

    gameObject->transform.SetPosition(r.position);
    lastMove = r;
    return r;
}

void KinematicBody2D::OnFixedUpdate(float dt) {
    // Snapshot prev = current world РАНО (до движения этого step'а).
    // Render будет лерпить между этой prev и cur (post-move).
    SnapshotPreStep();
    if (!autoMove) return;
    // dt здесь — m_FixedStep (детерминированный, обычно 1/60). Не клампим,
    // потому что engine уже гарантирует разумную верхнюю границу.
    MoveAndCollide(velocity * dt);
    // Стандартная collision-response: на ударе обнуляем компоненту скорости.
    if (lastMove.hitX) velocity.x = 0.0f;
    if (lastMove.hitY) velocity.y = 0.0f;
}

} // namespace Fire2D
