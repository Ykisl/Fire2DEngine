#pragma once

#include "Fire2D/Graphics/HDRColor.h"
#include "Fire2D/Graphics/Volume/VolumeComponent.h"

namespace Fire2D::Graphics {

// Цветокоррекция кадра - override объёма (Unity URP / HDRP Color Adjustments):
// на выводе кадра одним проходом с bloom и тонмаппером. Порядок: экспозиция ->
// + bloom -> цветовой фильтр -> контраст -> насыщенность -> тонмаппер -> sRGB.
// Нужен linear-пайплайн. Дефолты ничего не меняют.
class ColorAdjustments final : public VolumeComponent {
public:
    VolumeParameter<float>    postExposure { this, 0.0f };        // EV (стопы): 1 - вдвое ярче
    VolumeParameter<float>    contrast     { this, 0.0f };        // -100..100: вокруг серого 18%
    VolumeParameter<HDRColor> colorFilter  { this, HDRColor{} };  // умножает кадр (белый - без изменений)
    VolumeParameter<float>    saturation   { this, 0.0f };        // -100..100: -100 - ч/б

    bool IsActive() const {
        return postExposure.value != 0.0f || contrast.value != 0.0f || saturation.value != 0.0f
            || !(colorFilter.value == HDRColor{});
    }
};

} // namespace Fire2D::Graphics
