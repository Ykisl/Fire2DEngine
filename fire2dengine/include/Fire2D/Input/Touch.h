#pragma once

#include "Fire2D/Input/TouchPhase.h"
#include "Fire2D/Math/Vec2.h"

#include <cstdint>

namespace Fire2D::Input {

struct Touch {
    int32_t           id = -1;
    Math::Vec2        position{};
    Math::Vec2        deltaPosition{};
    TouchPhase        phase = TouchPhase::Canceled;
};

} // namespace Fire2D::Input
