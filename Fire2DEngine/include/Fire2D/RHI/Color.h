#pragma once

namespace Fire2D::RHI {

// 32-битный RGBA в линейном плавающем формате [0..1] на канал.
// Используется в clearColor, BlendState constant, vertex-цветах и т.п.
struct Color4f { float r = 0.0f, g = 0.0f, b = 0.0f, a = 1.0f; };

} // namespace Fire2D::RHI
