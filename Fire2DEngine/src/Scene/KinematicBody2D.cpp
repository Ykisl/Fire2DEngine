#include "Fire2D/Scene/KinematicBody2D.h"

#include "Fire2D/Physics/BoxCollider.h"
#include "Fire2D/Physics/CircleCollider.h"
#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/Tilemap/Tilemap.h"

namespace Fire2D {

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
        // Делегируем Tilemap::MoveAABB — он сам edge-touch EPS, axis-by-axis
        // resolve и т.п. Возвращает свой MoveResult — пере-маппим.
        const auto tr = tilemap->MoveAABB(from, halfSize, delta);
        r.position = tr.position;
        r.hitX     = tr.hitX;
        r.hitY     = tr.hitY;
        r.grounded = tr.grounded;
        r.ceiling  = tr.ceiling;
    } else {
        // Без tilemap — простая трансляция, никаких блокировок.
        r.position = from + delta;
    }

    gameObject->transform.SetPosition(r.position);
    lastMove = r;
    return r;
}

void KinematicBody2D::OnLateUpdate(float dt) {
    if (!autoMove) return;
    // Clamp big spikes — типично для платформера, чтобы при tab-out на 1 сек
    // не телепортировались через стены.
    if (dt > 0.05f) dt = 0.05f;
    MoveAndCollide(velocity * dt);
    // Стандартная collision-response: на ударе обнуляем компоненту скорости.
    if (lastMove.hitX) velocity.x = 0.0f;
    if (lastMove.hitY) velocity.y = 0.0f;
}

} // namespace Fire2D
