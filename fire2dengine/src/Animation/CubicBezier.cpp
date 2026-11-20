#include "Fire2D/Animation/CubicBezier.h"

#include <cmath>

namespace Fire2D::Animation {

namespace {

// Кубическая Безье с концами 0 и 1: B(s) = 3(1-s)^2 s p1 + 3(1-s) s^2 p2 + s^3.
float Curve(float p1, float p2, float s) {
    const float a = 1.0f - 3.0f * p2 + 3.0f * p1;
    const float b = 3.0f * p2 - 6.0f * p1;
    const float c = 3.0f * p1;
    return ((a * s + b) * s + c) * s;
}

float CurveSlope(float p1, float p2, float s) {
    const float a = 1.0f - 3.0f * p2 + 3.0f * p1;
    const float b = 3.0f * p2 - 6.0f * p1;
    const float c = 3.0f * p1;
    return (3.0f * a * s + 2.0f * b) * s + c;
}

} // namespace

float CubicBezier::Evaluate(float t) const {
    if (t <= 0.0f) return 0.0f;
    if (t >= 1.0f) return 1.0f;
    if (IsLinear()) return t;

    // s, при котором x(s) = t: Ньютон, при плохом наклоне - деление пополам
    // (x(s) монотонна при x1, x2 в [0, 1]).
    float s = t;
    for (int i = 0; i < 8; ++i) {
        const float err   = Curve(x1, x2, s) - t;
        const float slope = CurveSlope(x1, x2, s);
        if (std::fabs(err) < 1e-6f) return Curve(y1, y2, s);
        if (std::fabs(slope) < 1e-6f) break;
        s -= err / slope;
    }
    float lo = 0.0f, hi = 1.0f;
    s = t;
    for (int i = 0; i < 32; ++i) {
        const float x = Curve(x1, x2, s);
        if (std::fabs(x - t) < 1e-6f) break;
        (x < t ? lo : hi) = s;
        s = 0.5f * (lo + hi);
    }
    return Curve(y1, y2, s);
}

} // namespace Fire2D::Animation
