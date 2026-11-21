#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Color.h"

namespace Fire2D {

// HDR-цвет (Unity [ColorUsage(hdr: true)] / HDR Color Picker): базовый цвет +
// интенсивность в СТОПАХ экспозиции. Итог = цвет * 2^intensity - яркость больше
// 1 для эмиссии, оттенка bloom, цветового фильтра. Базовый цвет - author-значение
// (sRGB, 0..1, как Color по всему движку), в render-space переводится до умножения
// на 2^intensity - сам множитель уже линейный (не проходит sRGB-кривую).
//
//   mat->SetColor("_EmissionColor", HDRColor(Color::Hex(0x66CCFF), 2.0f));   // в 4 раза ярче
//   bloom.tint.Override(HDRColor(Color::Hex(0xFFE0C0)));   // override Bloom объёма
//
// +1 стоп - вдвое ярче, -1 - вдвое темнее; 0 - обычный Color.
struct HDRColor {
    Color color     = Color::White();   // базовый цвет, sRGB author (альфа - как есть)
    float intensity = 0.0f;             // стопы: множитель 2^intensity

    constexpr HDRColor() = default;
    constexpr HDRColor(Color c, float stops = 0.0f) : color(c), intensity(stops) {}

    // Множитель яркости 2^intensity.
    FIRE2D_EXPORT float Scale() const;
    // Итоговый цвет в render-space (linear под linear-пайплайном): ToRender(color)
    // * 2^intensity по rgb, альфа без множителя. Его пишут в шейдер.
    FIRE2D_EXPORT Color ToRender() const;
    // Итоговый author-цвет без пайплайна: color.rgb * 2^intensity (для логов/UI).
    FIRE2D_EXPORT Color Value() const;

    // Из линейного цвета с любой яркостью: интенсивность = log2 самого яркого
    // канала, если он > 1 (иначе 0), базовый цвет - в author-sRGB (как
    // показывает HDR-пипетка Unity). Обратно - ToRender() при linear-пайплайне.
    FIRE2D_EXPORT static HDRColor FromLinear(Color linear);

    constexpr bool operator==(const HDRColor& o) const {
        return color.r == o.color.r && color.g == o.color.g && color.b == o.color.b
            && color.a == o.color.a && intensity == o.intensity;
    }
};

} // namespace Fire2D
