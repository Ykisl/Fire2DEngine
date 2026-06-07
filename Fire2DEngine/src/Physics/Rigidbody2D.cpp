#include "Fire2D/Physics/Rigidbody2D.h"

#include "Fire2D/Physics/BoxCollider.h"
#include "Fire2D/Physics/CircleCollider.h"
#include "Fire2D/Scene/GameObject.h"

namespace Fire2D {

void Rigidbody2D::ApplyImpulseAt(Math::Vec2 impulse, Math::Vec2 worldPoint) {
    if (isKinematic || mass <= 0.0f) return;
    velocity += impulse * (1.0f / mass);
    if (inertia > 0.0f) {
        const Math::Vec2 center = gameObject ? gameObject->transform.position()
                                              : Math::Vec2{ 0.0f, 0.0f };
        const float rx = worldPoint.x - center.x;
        const float ry = worldPoint.y - center.y;
        // cross_2d(r, impulse) = r.x*imp.y - r.y*imp.x  (scalar angular impulse).
        angularVelocity += (rx * impulse.y - ry * impulse.x) / inertia;
    }
}

void Rigidbody2D::RecomputeInertia() {
    if (!gameObject || mass <= 0.0f) {
        inertia = 0.0f;
        return;
    }
    // Берём первый sibling-collider — пользователи обычно держат один.
    // Для composite (несколько colliders на одном объекте) пользователь
    // должен задать inertia вручную; auto-compute это конвенция для
    // типичного case "одно тело — один shape".
    if (auto* circle = gameObject->GetComponent<CircleCollider>()) {
        const float r = circle->EffectiveRadius();
        inertia = 0.5f * mass * r * r;
        return;
    }
    if (auto* box = gameObject->GetComponent<BoxCollider>()) {
        const Math::Vec2 hs = box->WorldHalfSize();
        const float w = hs.x * 2.0f;
        const float h = hs.y * 2.0f;
        inertia = mass * (w * w + h * h) / 12.0f;
        return;
    }
    // Нет collider'а — нечего вращать осмысленно; оставляем 0 (что эквивалентно
    // "бесконечная инерция, угловые impulse'ы игнорируются").
}

} // namespace Fire2D
