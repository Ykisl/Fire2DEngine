#pragma once

namespace Fire2D::UI {

// Внутренние отступы layout-группы. Все значения - в canvas pixel'ах.
struct LayoutPadding {
    float left   = 0.0f;
    float right  = 0.0f;
    float top    = 0.0f;
    float bottom = 0.0f;

    constexpr LayoutPadding() = default;
    constexpr LayoutPadding(float v)
        : left(v), right(v), top(v), bottom(v) {}
    constexpr LayoutPadding(float l, float r, float t, float b)
        : left(l), right(r), top(t), bottom(b) {}
};

} // namespace Fire2D::UI
