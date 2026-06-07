#pragma once

#include <cstdint>

namespace Fire2D::Animation {

// Поведение Tween на конце duration'а при SetLoops(loops, type).
//   Restart — t возвращается на 0, начинается сначала.
//   Yoyo    — направление инвертируется (forward → backward → forward).
enum class TweenLoopType : uint8_t {
    Restart = 0,
    Yoyo    = 1,
};

} // namespace Fire2D::Animation
