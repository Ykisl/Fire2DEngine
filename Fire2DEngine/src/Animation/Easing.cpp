#include "Fire2D/Animation/Easing.h"

#include <cmath>

namespace Fire2D::Animation {

namespace {

constexpr float kPi = 3.14159265358979323846f;

// Стандартные формулы (easings.net). Реализованы closed-form для скорости.

float InQuad(float t)    { return t * t; }
float OutQuad(float t)   { return 1.0f - (1.0f - t) * (1.0f - t); }
float InOutQuad(float t) {
    return t < 0.5f ? 2.0f * t * t
                    : 1.0f - 0.5f * (2.0f * (1.0f - t)) * (2.0f * (1.0f - t));
}

float InCubic(float t)    { return t * t * t; }
float OutCubic(float t)   { const float u = 1.0f - t; return 1.0f - u * u * u; }
float InOutCubic(float t) {
    if (t < 0.5f) return 4.0f * t * t * t;
    const float u = 2.0f - 2.0f * t;
    return 1.0f - 0.5f * u * u * u;
}

float InSine(float t)    { return 1.0f - std::cos(t * kPi * 0.5f); }
float OutSine(float t)   { return std::sin(t * kPi * 0.5f); }
float InOutSine(float t) { return 0.5f * (1.0f - std::cos(kPi * t)); }

float InExpo(float t)    { return t == 0.0f ? 0.0f : std::pow(2.0f, 10.0f * (t - 1.0f)); }
float OutExpo(float t)   { return t == 1.0f ? 1.0f : 1.0f - std::pow(2.0f, -10.0f * t); }
float InOutExpo(float t) {
    if (t == 0.0f) return 0.0f;
    if (t == 1.0f) return 1.0f;
    return t < 0.5f
        ? 0.5f * std::pow(2.0f, 20.0f * t - 10.0f)
        : 1.0f - 0.5f * std::pow(2.0f, -20.0f * t + 10.0f);
}

float OutBack(float t) {
    constexpr float c1 = 1.70158f;
    constexpr float c3 = c1 + 1.0f;
    const float u = t - 1.0f;
    return 1.0f + c3 * u * u * u + c1 * u * u;
}

float OutElastic(float t) {
    if (t == 0.0f) return 0.0f;
    if (t == 1.0f) return 1.0f;
    constexpr float c4 = (2.0f * kPi) / 3.0f;
    return std::pow(2.0f, -10.0f * t) * std::sin((t * 10.0f - 0.75f) * c4) + 1.0f;
}

float OutBounce(float t) {
    constexpr float n1 = 7.5625f;
    constexpr float d1 = 2.75f;
    if (t < 1.0f / d1) {
        return n1 * t * t;
    } else if (t < 2.0f / d1) {
        const float u = t - 1.5f / d1;
        return n1 * u * u + 0.75f;
    } else if (t < 2.5f / d1) {
        const float u = t - 2.25f / d1;
        return n1 * u * u + 0.9375f;
    } else {
        const float u = t - 2.625f / d1;
        return n1 * u * u + 0.984375f;
    }
}

} // namespace

float ApplyEasing(Easing e, float t) {
    switch (e) {
        case Easing::Linear:     return t;
        case Easing::InQuad:     return InQuad(t);
        case Easing::OutQuad:    return OutQuad(t);
        case Easing::InOutQuad:  return InOutQuad(t);
        case Easing::InCubic:    return InCubic(t);
        case Easing::OutCubic:   return OutCubic(t);
        case Easing::InOutCubic: return InOutCubic(t);
        case Easing::InSine:     return InSine(t);
        case Easing::OutSine:    return OutSine(t);
        case Easing::InOutSine:  return InOutSine(t);
        case Easing::InExpo:     return InExpo(t);
        case Easing::OutExpo:    return OutExpo(t);
        case Easing::InOutExpo:  return InOutExpo(t);
        case Easing::OutBack:    return OutBack(t);
        case Easing::OutElastic: return OutElastic(t);
        case Easing::OutBounce:  return OutBounce(t);
    }
    return t;
}

} // namespace Fire2D::Animation
