#pragma once

#include "Fire2D/Graphics/HDRColor.h"

namespace Fire2D::Graphics {

// Bloom HDR-кадра (Unity URP Bloom). Работает при камере с allowHDR: яркое
// выше threshold расплывается ореолом. intensity 0 - выключен.
struct BloomSettings {
    float    intensity     = 0.0f;   // сила ореола (0 - выкл.)
    float    threshold     = 1.0f;   // яркость (linear), с которой начинается свечение
    float    thresholdKnee = 0.5f;   // мягкость порога: доля threshold под плавный вход
    float    scatter       = 0.7f;   // 0..1: шире (1) или плотнее (0) ореол
    HDRColor tint;                   // цвет ореола (белый - цвет источника)
    float    clamp         = 65472.0f;   // предел яркости источника (вспышки, NaN-защита)
    int      maxIterations = 6;      // уровней уменьшения (каждый - вдвое): радиус ореола
};

} // namespace Fire2D::Graphics
