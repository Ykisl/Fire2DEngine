#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Vec4.h"
#include "Fire2D/RHI/IBuffer.h"

#include <cstddef>
#include <cstdint>

namespace Fire2D::Graphics {

// Освещение сцены для шейдеров (forward, один набор источников на кадр).
//
// std140 layout должен совпадать с HLSL-инжекцией Fire2DShaderc (пасс,
// ссылающийся на GetLight/SampleAmbient/LightConstants/u_Light*):
//
//   cbuffer LightConstants : register(b3) {
//       float4 u_AmbientSky;               // rgb = небо * intensity (render-space)
//       float4 u_AmbientEquator;           // rgb = горизонт
//       float4 u_AmbientGround;            // rgb = земля
//       float4 u_LightCount;               // x = число источников
//       float4 u_LightPosition[16];        // xyz = позиция (point/spot) | направление
//                                          //       НА свет (directional); w = 1 | 0
//       float4 u_LightColor[16];           // rgb = color * intensity (render-space)
//       float4 u_LightAttenuation[16];     // x = 1/range^2 (0 = без затухания),
//                                          // y/z = spot scale/offset (0/1 = не spot)
//       float4 u_LightSpotDir[16];         // xyz = -forward spot-света (на свет)
//   };
//
// UBO bindings (по всему движку):
//   0 EngineConstants, 1 MaterialConstants, 2 InstanceConstants,
//   3 LightConstants
inline constexpr int      kMaxLights             = 16;
inline constexpr uint32_t kLightConstantsBinding = 3;

struct LightConstantsLayout {
    Math::Vec4 u_AmbientSky                    {};   // offset 0
    Math::Vec4 u_AmbientEquator                {};   // offset 16
    Math::Vec4 u_AmbientGround                 {};   // offset 32
    Math::Vec4 u_LightCount                    {};   // offset 48
    Math::Vec4 u_LightPosition   [kMaxLights]  {};   // offset 64
    Math::Vec4 u_LightColor      [kMaxLights]  {};   // offset 320
    Math::Vec4 u_LightAttenuation[kMaxLights]  {};   // offset 576
    Math::Vec4 u_LightSpotDir    [kMaxLights]  {};   // offset 832
};
static_assert(sizeof(LightConstantsLayout) == 1088, "LightConstants std140 layout");
static_assert(offsetof(LightConstantsLayout, u_LightPosition)    == 64,  "u_LightPosition offset");
static_assert(offsetof(LightConstantsLayout, u_LightColor)       == 320, "u_LightColor offset");
static_assert(offsetof(LightConstantsLayout, u_LightAttenuation) == 576, "u_LightAttenuation offset");
static_assert(offsetof(LightConstantsLayout, u_LightSpotDir)     == 832, "u_LightSpotDir offset");

// Глобальный UBO. Создаётся лениво (нужен активный device) с нулевым светом
// и сразу привязывается к kLightConstantsBinding - освещаемый шейдер никогда
// не читает непривязанный блок (WebGL2 счёл бы такой draw ошибкой).
FIRE2D_EXPORT RHI::IBuffer* LightConstantsUbo();

// Залить данные кадра и привязать (Scene::Render перед проходами).
FIRE2D_EXPORT void UploadLightConstants(const LightConstantsLayout& data);

// Сброс синглтона (shutdown / device-loss).
FIRE2D_EXPORT void ResetLightConstantsUbo();

} // namespace Fire2D::Graphics
