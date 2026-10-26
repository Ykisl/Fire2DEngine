#pragma once

#include <cstdint>

namespace Fire2D::RHI {

// Функция сравнения. Используется в DepthState (depth-test func) и в
// StencilState (stencil-compare func) - у GL/Vulkan это один и тот же
// набор предикатов, поэтому общий enum.
enum class CompareOp : uint8_t {
    Never,
    Less,
    LessEqual,
    Equal,
    NotEqual,
    GreaterEqual,
    Greater,
    Always,
};

} // namespace Fire2D::RHI
