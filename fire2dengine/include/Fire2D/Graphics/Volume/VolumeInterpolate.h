#pragma once

#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Graphics/HDRColor.h"

#include <type_traits>

namespace Fire2D::Graphics {

// Смешивание значения параметра объёма (Unity VolumeParameter<T>.Interp): от
// from к to с долей t (0..1). float, векторы, Color, HDRColor - линейно; целые -
// с отбрасыванием дробной части (как Unity IntParameter); bool, enum и прочие
// типы - ступенькой: любой ненулевой вес берёт to (как Unity BoolParameter).
// Свой тип параметра: перегрузка VolumeInterpolate(const T&, const T&, float)
// в пространстве имён типа (находится по ADL).
inline float VolumeInterpolate(float from, float to, float t) { return from + (to - from) * t; }

inline Color VolumeInterpolate(const Color& from, const Color& to, float t) { return Color::Lerp(from, to, t); }

inline HDRColor VolumeInterpolate(const HDRColor& from, const HDRColor& to, float t) {
    return HDRColor(Color::Lerp(from.color, to.color, t), from.intensity + (to.intensity - from.intensity) * t);
}

template <class T>
T VolumeInterpolate(const T& from, const T& to, float t) {
    if constexpr (std::is_same_v<T, bool> || std::is_enum_v<T>) {
        return t > 0.0f ? to : from;
    } else if constexpr (std::is_floating_point_v<T>) {
        return T(from + (to - from) * t);
    } else if constexpr (std::is_integral_v<T>) {
        return T(double(from) + (double(to) - double(from)) * double(t));
    } else if constexpr (requires { from + (to - from) * t; }) {
        return from + (to - from) * t;   // Vec2 / Vec3 / Vec4
    } else {
        return t > 0.0f ? to : from;
    }
}

} // namespace Fire2D::Graphics
