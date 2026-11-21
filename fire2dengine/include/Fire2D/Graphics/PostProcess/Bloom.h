#pragma once

#include "Fire2D/Graphics/HDRColor.h"
#include "Fire2D/Graphics/PostProcess/BloomSettings.h"
#include "Fire2D/Graphics/Volume/VolumeComponent.h"

namespace Fire2D::Graphics {

// Bloom HDR-кадра - override объёма (Unity URP / HDRP Bloom): яркое выше
// threshold расплывается ореолом. Нужна камера с allowHDR и linear-пайплайн.
// intensity 0 (дефолт) - выключен.
class Bloom final : public VolumeComponent {
public:
    VolumeParameter<float>    intensity     { this, 0.0f };       // сила ореола (0 - выкл.)
    VolumeParameter<float>    threshold     { this, 1.0f };       // яркость (linear), с которой начинается свечение
    VolumeParameter<float>    thresholdKnee { this, 0.5f };       // мягкость порога: доля threshold под плавный вход
    VolumeParameter<float>    scatter       { this, 0.7f };       // 0..1: шире (1) или плотнее (0) ореол
    VolumeParameter<HDRColor> tint          { this, HDRColor{} }; // цвет ореола (белый - цвет источника)
    VolumeParameter<float>    clamp         { this, 65472.0f };   // предел яркости источника (вспышки, NaN-защита)
    VolumeParameter<int>      maxIterations { this, 6 };          // уровней уменьшения (каждый - вдвое): радиус ореола

    bool IsActive() const { return intensity.value > 0.0f; }

    // Параметры для BloomRenderer.
    BloomSettings Settings() const {
        BloomSettings s;
        s.intensity     = intensity.value;
        s.threshold     = threshold.value;
        s.thresholdKnee = thresholdKnee.value;
        s.scatter       = scatter.value;
        s.tint          = tint.value;
        s.clamp         = clamp.value;
        s.maxIterations = maxIterations.value;
        return s;
    }
};

} // namespace Fire2D::Graphics
