#pragma once

#include "Fire2D/Math/Vec3.h"

#include <cstdint>

namespace Fire2D::Graphics {

// Смещение вершины шейпкея при полном весе (Unity blend shape frame: deltaVertices
// / deltaNormals), в пространстве меша.
struct BlendShapeDelta {
    uint32_t   vertex = 0;
    Math::Vec3 deltaPosition{ 0.0f, 0.0f, 0.0f };
    Math::Vec3 deltaNormal{ 0.0f, 0.0f, 0.0f };
};

} // namespace Fire2D::Graphics
