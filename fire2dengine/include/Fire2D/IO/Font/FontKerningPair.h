#pragma once

#include <cstdint>

namespace Fire2D::IO {

// Сдвиг пера между first и second (пиксели при baseSize, обычно < 0 - "AV", "To").
struct FontKerningPair {
    uint32_t first  = 0;
    uint32_t second = 0;
    float    amount = 0.0f;
};

} // namespace Fire2D::IO
