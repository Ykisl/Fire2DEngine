#pragma once

namespace Fire2D::Input {

// Переносимые кнопки мыши; платформенный backend переводит свои коды в этот enum.
enum class MouseButton : int {
    Left   = 0,
    Right  = 1,
    Middle = 2,
    X1     = 3,
    X2     = 4,

    Count  = 8,
};

} // namespace Fire2D::Input
