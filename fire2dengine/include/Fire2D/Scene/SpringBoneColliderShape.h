#pragma once

#include <cstdint>

namespace Fire2D {

enum class SpringBoneColliderShape : uint8_t {
    Sphere,    // шар радиуса radius в center
    Capsule,   // капсула вдоль локальной Y кости: от center на height, радиус radius
};

} // namespace Fire2D
