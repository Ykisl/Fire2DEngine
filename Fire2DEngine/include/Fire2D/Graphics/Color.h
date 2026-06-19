#pragma once

#include "Fire2D/Math/Vec4.h"

#include <cmath>
#include <cstdint>

namespace Fire2D {

// Linear RGBA цвет [0..1] на канал. Используется ВСЮДУ где речь о цвете:
// Image/Text/SpriteRenderer/Selectable/vertex colors/debug draw/Material и т.д.
//
// Бинарно совместим с Math::Vec4 (4 contiguous float'а в порядке r,g,b,a) -
// implicit конверт в Vec4 для legacy mesh / Material::SetVec4 паттернов.
// Vec4 → Color НЕ implicit (semantic gap: Vec4 это абстрактный вектор,
// а Color - конкретный rgba; конвертировать стоит явно если нужно).
//
// Named константы (Color::White(), Color::Red(), ...) - static constexpr
// функции вместо variables. constexpr-friendly, инлайнятся в литерал,
// нет проблем с incomplete-type при определении static member своего же
// типа inside-class.
struct Color {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    float a = 1.0f;

    constexpr Color() = default;
    constexpr Color(float r_, float g_, float b_, float a_ = 1.0f)
        : r(r_), g(g_), b(b_), a(a_) {}

    // Implicit Vec4 - vertex buffer'ы и Material::SetVec4 продолжают работать.
    constexpr operator Math::Vec4() const { return { r, g, b, a }; }

    // Exact bit-equality. Для tolerance-сравнения используй ApproxEquals.
    friend constexpr bool operator==(const Color& x, const Color& y) {
        return x.r == y.r && x.g == y.g && x.b == y.b && x.a == y.a;
    }
    friend constexpr bool operator!=(const Color& x, const Color& y) {
        return !(x == y);
    }

    // --- Hex factory ---
    // 0xRRGGBBAA. Пример: Color::Hex(0x80C0FFFF)  - light blue, opaque.
    static constexpr Color Hex(std::uint32_t rgba) {
        return {
            ((rgba >> 24) & 0xFFu) / 255.0f,
            ((rgba >> 16) & 0xFFu) / 255.0f,
            ((rgba >>  8) & 0xFFu) / 255.0f,
            ( rgba        & 0xFFu) / 255.0f,
        };
    }
    // 0xRRGGBB + явная alpha. Пример: Color::Hex(0x80C0FF, 0.5f).
    static constexpr Color Hex(std::uint32_t rgb, float alpha) {
        return {
            ((rgb >> 16) & 0xFFu) / 255.0f,
            ((rgb >>  8) & 0xFFu) / 255.0f,
            ( rgb        & 0xFFu) / 255.0f,
            alpha,
        };
    }

    // --- Утилиты ---
    // Тот же цвет, но с новой alpha. Удобно для эффектов fade без
    // переписывания rgb (img->color = original.WithAlpha(0.5f)).
    constexpr Color WithAlpha(float newA) const { return { r, g, b, newA }; }

    static constexpr Color Lerp(Color x, Color y, float t) {
        return {
            x.r + (y.r - x.r) * t,
            x.g + (y.g - x.g) * t,
            x.b + (y.b - x.b) * t,
            x.a + (y.a - x.a) * t,
        };
    }

    // --- Named constants (Unity-style) ---
    static constexpr Color White()       { return { 1.0f, 1.0f, 1.0f, 1.0f }; }
    static constexpr Color Black()       { return { 0.0f, 0.0f, 0.0f, 1.0f }; }
    static constexpr Color Red()         { return { 1.0f, 0.0f, 0.0f, 1.0f }; }
    static constexpr Color Green()       { return { 0.0f, 1.0f, 0.0f, 1.0f }; }
    static constexpr Color Blue()        { return { 0.0f, 0.0f, 1.0f, 1.0f }; }
    static constexpr Color Yellow()      { return { 1.0f, 1.0f, 0.0f, 1.0f }; }
    static constexpr Color Cyan()        { return { 0.0f, 1.0f, 1.0f, 1.0f }; }
    static constexpr Color Magenta()     { return { 1.0f, 0.0f, 1.0f, 1.0f }; }
    static constexpr Color Gray()        { return { 0.5f, 0.5f, 0.5f, 1.0f }; }
    static constexpr Color Transparent() { return { 0.0f, 0.0f, 0.0f, 0.0f }; }
};

// --- sRGB <-> linear (color-management boundary helpers) -------------------
//
// КРИТИЧНО: НЕ встроены в Color ctor/Lerp/Hex/operator намеренно. Иначе
// каждый существующий вызов молча конвертировался бы дважды. Это явные
// boundary-функции - вызываются ТОЛЬКО на границе записи цвета в GPU
// (vertex color, uniform tint, camera backgroundColor), и только когда включён
// linear-пайплайн (Graphics::ColorPipeline::LinearEnabled()).
//
// Конвертят только RGB; alpha линейна всегда и НЕ трогается. Формулы -
// стандартный sRGB EOTF/OETF (IEC 61966-2-1).
inline float SrgbToLinear(float c) {
    return (c <= 0.04045f) ? (c / 12.92f)
                           : std::pow((c + 0.055f) / 1.055f, 2.4f);
}
inline float LinearToSrgb(float c) {
    return (c <= 0.0031308f) ? (c * 12.92f)
                             : (1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f);
}
inline Color SrgbToLinear(const Color& c) {
    return { SrgbToLinear(c.r), SrgbToLinear(c.g), SrgbToLinear(c.b), c.a };
}
inline Color LinearToSrgb(const Color& c) {
    return { LinearToSrgb(c.r), LinearToSrgb(c.g), LinearToSrgb(c.b), c.a };
}

} // namespace Fire2D
