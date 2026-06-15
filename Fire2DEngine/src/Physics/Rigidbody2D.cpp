#include "Fire2D/Physics/Rigidbody2D.h"

#include "Fire2D/Physics/BoxCollider.h"
#include "Fire2D/Physics/CircleCollider.h"
#include "Fire2D/Physics/PolygonCollider.h"
#include "Fire2D/Scene/GameObject.h"

#include <cmath>

namespace Fire2D {

// OnAttach, SnapshotPreStep, RenderPositionOverride, RenderRotationOverride -
// унаследованы от Body2D, ничего здесь не нужно переопределять.

void Rigidbody2D::ApplyImpulseAt(Math::Vec2 impulse, Math::Vec2 worldPoint) {
    if (isKinematic || mass <= 0.0f) return;
    velocity += impulse * (1.0f / mass);
    if (inertia > 0.0f) {
        const Math::Vec2 center = gameObject ? Math::Vec2{ gameObject->transform.position() }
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
    // Берём первый sibling-collider - пользователи обычно держат один.
    // Для composite (несколько colliders на одном объекте) пользователь
    // должен задать inertia вручную; auto-compute это конвенция для
    // типичного case "одно тело - один shape".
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
    if (auto* poly = gameObject->GetComponent<PolygonCollider>()) {
        // Polygon moment of inertia (около centroid'а, предполагаем что local
        // origin = centroid - для PolygonCollider::Regular это так автоматом).
        // Formula:
        //   A   = ½·|Σ cross(v_i, v_{i+1})|
        //   I/ρ = (1/12)·Σ |cross(v_i, v_{i+1})| · (v_i·v_i + v_i·v_{i+1} + v_{i+1}·v_{i+1})
        //   ρ   = mass / A  (uniform density)
        //   I   = (m / (6·A)) · Σ |cross| · (|v_i|² + v_i·v_{i+1} + |v_{i+1}|²)
        const auto& vs = poly->vertices;
        const int N = static_cast<int>(vs.size());
        if (N < 3) { inertia = 0.0f; return; }
        // Учтём scale (rotation не меняет moment of inertia).
        const Math::Vec2 s = gameObject->transform.scale();
        float sumNum = 0.0f;
        float sumA   = 0.0f;
        for (int i = 0; i < N; ++i) {
            const Math::Vec2 v0{ vs[i].x * s.x, vs[i].y * s.y };
            const Math::Vec2 v1{ vs[(i + 1) % N].x * s.x, vs[(i + 1) % N].y * s.y };
            const float cross = std::fabs(v0.x * v1.y - v0.y * v1.x);
            const float dot0  = v0.x * v0.x + v0.y * v0.y;
            const float dot01 = v0.x * v1.x + v0.y * v1.y;
            const float dot1  = v1.x * v1.x + v1.y * v1.y;
            sumNum += cross * (dot0 + dot01 + dot1);
            sumA   += cross;
        }
        const float area = 0.5f * sumA;
        if (area > 1e-8f) inertia = (mass * sumNum) / (6.0f * sumA);
        else              inertia = 0.0f;
        return;
    }
    // Нет collider'а - нечего вращать осмысленно; оставляем 0 (что эквивалентно
    // "бесконечная инерция, угловые impulse'ы игнорируются").
}

} // namespace Fire2D
