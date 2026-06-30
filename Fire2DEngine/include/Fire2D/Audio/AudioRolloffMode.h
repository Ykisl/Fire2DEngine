#pragma once

#include <cstdint>

namespace Fire2D {

// Как дистанция source->listener мапится в коэффициент затухания между
// minDistance и maxDistance. Имена - Unity-parity (AudioRolloffMode).
enum class AudioRolloffMode : uint8_t {
    Logarithmic,  // Unity-дефолт: громкость ~ minDistance / distance
    Linear,       // линейный спад 1 -> 0 над [minDistance, maxDistance]
    Custom,       // по RolloffCurve (t in [0,1] = доля пути min->max)
};

} // namespace Fire2D
