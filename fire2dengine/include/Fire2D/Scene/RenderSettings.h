#pragma once

#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Math/Vec3.h"

#include <cstdint>

namespace Fire2D {

// Источник фонового (ambient) освещения - Unity AmbientMode.
enum class AmbientMode : uint8_t {
    Trilight,   // градиент: небо (нормаль вверх) / горизонт / земля (вниз)
    Flat,       // один цвет - ambientSkyColor (Unity ambientLight)
};

// Настройки освещения сцены (Unity RenderSettings). Живут на Scene - у
// каждой сцены свои, сбрасываются со сменой сцены:
//
//   void OnLoad() override {
//       renderSettings.ambientSkyColor = Color::Hex(0x8090A0);
//       renderSettings.ambientIntensity = 0.6f;
//   }
//
// Цвета - author-значения (sRGB), как у Color по всему движку. Ambient
// домножается на albedo освещаемых материалов (SimpleLit) - без источников
// света объект виден только им.
struct RenderSettings {
    bool operator==(const RenderSettings&) const = default;

    AmbientMode ambientMode         = AmbientMode::Trilight;
    // Дефолты - градиент Unity по умолчанию.
    Color       ambientSkyColor     = { 0.212f, 0.227f, 0.259f, 1.0f };
    Color       ambientEquatorColor = { 0.114f, 0.125f, 0.133f, 1.0f };
    Color       ambientGroundColor  = { 0.047f, 0.043f, 0.035f, 1.0f };
    float       ambientIntensity    = 1.0f;

    // Тени направленного света (Unity QualitySettings.shadow*). Карта теней -
    // каскады вокруг главной камеры до shadowDistance; дальше тени нет (у края -
    // плавное гашение на последних 10%).
    float       shadowDistance      = 50.0f;   // мировые единицы от камеры
    int         shadowCascades      = 4;       // 1, 2 или 4
    uint32_t    shadowResolution    = 2048;    // сторона карты ОДНОГО каскада, px
    // Границы каскадов - доли shadowDistance (Unity cascade2Split / cascade4Split).
    float       shadowCascade2Split = 0.333f;
    Math::Vec3  shadowCascade4Split = { 0.067f, 0.2f, 0.467f };
};

} // namespace Fire2D
