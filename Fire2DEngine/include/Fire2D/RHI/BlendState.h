#pragma once

#include <cstdint>

namespace Fire2D::RHI {

enum class BlendFactor : uint8_t {
    Zero, One,
    SrcAlpha, OneMinusSrcAlpha,
    DstAlpha, OneMinusDstAlpha,
    SrcColor, OneMinusSrcColor,
    DstColor, OneMinusDstColor,
};

enum class BlendOp : uint8_t { Add, Subtract, ReverseSubtract, Min, Max };

// Состояние смешивания. По умолчанию выключено — типичный непрозрачный
// рендер. Для 2D-спрайтов используется SrcAlpha/OneMinusSrcAlpha.
struct BlendState {
    bool        enabled  = false;
    BlendFactor srcColor = BlendFactor::SrcAlpha;
    BlendFactor dstColor = BlendFactor::OneMinusSrcAlpha;
    BlendOp     opColor  = BlendOp::Add;
    BlendFactor srcAlpha = BlendFactor::One;
    BlendFactor dstAlpha = BlendFactor::OneMinusSrcAlpha;
    BlendOp     opAlpha  = BlendOp::Add;
};

} // namespace Fire2D::RHI
