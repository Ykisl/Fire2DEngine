#pragma once

#include <cstdint>

namespace Fire2D::RHI {

// Прямоугольник в пикселях окна. Координаты - снизу-влево (OpenGL-стиль).
struct Viewport { int32_t x = 0, y = 0, width = 0, height = 0; };

} // namespace Fire2D::RHI
