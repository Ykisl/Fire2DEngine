#include "Fire2D/Scene/SpringBoneCollider.h"

#include "Fire2D/Scene/GameObject.h"

#include <algorithm>

namespace Fire2D {

bool SpringBoneCollider::PushOut(Math::Vec3& p, float pointRadius) const {
    if (!gameObject) return false;
    const Math::Quat rot = gameObject->transform.rotation();
    const Math::Vec3 c   = gameObject->transform.position() + rot * center;
    Math::Vec3 closest = c;
    if (shape == SpringBoneColliderShape::Capsule) {
        const float half = std::max(0.0f, height * 0.5f - radius);
        if (half > 0.0f) {
            const Math::Vec3 axis = (rot * rotation) * Math::Vec3{ 0.0f, 1.0f, 0.0f };
            const float t = std::clamp(Math::Dot(p - c, axis), -half, half);
            closest = c + axis * t;
        }
    }
    Math::Vec3 d = p - closest;
    const float r = radius + pointRadius;
    const float d2 = Math::LengthSq(d);
    if (d2 >= r * r) return false;
    if (d2 < 1e-12f) d = rot * Math::Vec3{ 0.0f, 0.0f, 1.0f };   // в самой оси - наружу вперёд
    p = closest + Math::Normalize(d) * r;
    return true;
}

} // namespace Fire2D
