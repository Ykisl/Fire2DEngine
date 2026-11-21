#pragma once

#include <string>

namespace Fire2D::IO {

// Hit-группа шейдера трассировки: closest-hit и (необязательный) any-hit.
struct RayTracingHitGroup {
    std::string name;
    std::string closestHit;
    std::string anyHit;
};

} // namespace Fire2D::IO
