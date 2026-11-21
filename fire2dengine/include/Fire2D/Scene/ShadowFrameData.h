#pragma once

#include "Fire2D/Graphics/LightConstants.h"
#include "Fire2D/Math/Mat4.h"
#include "Fire2D/Math/Vec4.h"

#include <array>

namespace Fire2D {

class Light;

// Тени кадра для шейдеров: что нарисовал Render::ShadowPass. BuildLightConstants
// кладёт это в LightConstants (u_Shadow*), отмечая свет light как "с тенью".
struct ShadowFrameData {
    const Light* light        = nullptr;   // nullptr - теней в кадре нет
    float        strength     = 1.0f;
    bool         soft         = true;
    int          cascadeCount = 0;
    std::array<Math::Vec4, Graphics::kMaxShadowCascades> spheres{};    // xyz центр, w радиус^2
    std::array<Math::Mat4, Graphics::kMaxShadowCascades> matrices{};   // мир -> атлас
    Math::Vec4   atlasTexel{};   // (1/w, 1/h, w, h)
    Math::Vec4   fade{};         // saturate(расстояние * x + y) - гашение у shadowDistance
};

} // namespace Fire2D
