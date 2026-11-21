#pragma once

#include <cstdint>

namespace Fire2D::Graphics {

// Качество экранного AO: сколько направлений (срезов) и шагов по каждому.
enum class AmbientOcclusionQuality : uint8_t {
    Low    = 0,   // 2 среза x 4 шага
    Medium = 1,   // 3 x 6
    High   = 2,   // 4 x 8
};

} // namespace Fire2D::Graphics
