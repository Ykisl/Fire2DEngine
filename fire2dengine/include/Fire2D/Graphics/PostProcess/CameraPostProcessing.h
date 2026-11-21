#pragma once

#include "Fire2D/Graphics/HDRColor.h"
#include "Fire2D/Graphics/PostProcess/BloomSettings.h"
#include "Fire2D/Graphics/TonemappingMode.h"

namespace Fire2D::Graphics {

// Финальная обработка кадра камеры (Unity URP Bloom + Color Adjustments +
// Tonemapping): применяется на выводе кадра одним проходом, после
// пользовательских пост-эффектов (PostProcessStack). Нужен linear-пайплайн;
// HDR-яркость (выше 1) - у камеры с allowHDR.
//
//   cam->allowHDR = true;
//   cam->postProcessing.tonemapping     = TonemappingMode::AgX;
//   cam->postProcessing.postExposure    = 0.5f;   // EV
//   cam->postProcessing.bloom.intensity = 0.8f;
//
// Порядок: экспозиция -> + bloom -> цветовой фильтр -> контраст -> насыщенность
// -> тонмаппер -> sRGB. Дефолты ничего не меняют.
struct CameraPostProcessing {
    TonemappingMode tonemapping  = TonemappingMode::None;
    float           postExposure = 0.0f;   // EV (стопы): 1 - вдвое ярче
    float           contrast     = 0.0f;   // -100..100 (Unity): вокруг серого 18%
    float           saturation   = 0.0f;   // -100..100: -100 - ч/б
    HDRColor        colorFilter;           // умножает кадр (белый - без изменений)
    BloomSettings   bloom;

    // Что-то из обработки включено (иначе вывод кадра - прежняя копия).
    bool IsActive() const {
        return tonemapping != TonemappingMode::None || postExposure != 0.0f || contrast != 0.0f
            || saturation != 0.0f || bloom.intensity > 0.0f || !(colorFilter == HDRColor{});
    }
};

} // namespace Fire2D::Graphics
