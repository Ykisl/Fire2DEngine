#pragma once

#include "Fire2D/Fire2DExport.h"

#include <cstdint>

namespace Fire2D::Animation {

// Standard easing curves. Маппинг t∈[0,1] → eased∈[0,1] (но Out-Back/
// Elastic могут выходить за границы — это by design).
//
// Картинки кривых: easings.net (мы реализуем стандартный набор).
enum class Easing : uint8_t {
    Linear = 0,
    InQuad,    OutQuad,    InOutQuad,
    InCubic,   OutCubic,   InOutCubic,
    InSine,    OutSine,    InOutSine,
    InExpo,    OutExpo,    InOutExpo,
    OutBack,
    OutElastic,
    OutBounce,
};

// Apply easing function. Linear = identity. Все остальные — закрытая форма
// stateless function от t ∈ [0,1].
FIRE2D_EXPORT float ApplyEasing(Easing e, float t);

} // namespace Fire2D::Animation
