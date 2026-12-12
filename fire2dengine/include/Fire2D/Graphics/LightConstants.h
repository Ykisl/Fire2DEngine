#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Mat4.h"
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
//       float4 u_LightColor[16];           // rgb = color * intensity (render-space),
//                                          // w = Light.volumetricIntensity (туман)
//       float4 u_LightAttenuation[16];     // x = 1/range^2 (0 = без затухания),
//                                          // y/z = spot scale/offset (0/1 = не spot)
//       float4 u_LightSpotDir[16];         // xyz = -forward spot-света (на свет)
//       // --- тени (Render::ShadowPass) ---
//       float4 u_ShadowParams;             // x = индекс света с тенью + 1 (0 = теней нет),
//                                          // y = shadowStrength, z = число каскадов,
//                                          // w = 1 мягкая (3x3 PCF) | 0 жёсткая
//       float4 u_ShadowAtlasTexel;         // (1/w, 1/h, w, h) атласа каскадов
//       float4 u_ShadowFade;               // гашение у shadowDistance: saturate(d * x + y)
//       float4 u_ShadowCasterLight;        // проход теней: xyz = направление НА свет
//       float4 u_ShadowCasterBias;         // проход теней: x = сдвиг от света, y = по нормали (мир)
//       float4 u_CascadeSpheres[4];        // xyz = центр каскада, w = радиус^2 выбора
//       float4x4 u_ShadowMatrix[4];        // мир -> атлас: xy = uv (низ-лево), z = глубина [0,1]
//   };
//
// UBO bindings (по всему движку):
//   0 EngineConstants, 1 MaterialConstants, 2 InstanceConstants,
//   3 LightConstants
inline constexpr int      kMaxLights             = 16;
inline constexpr int      kMaxShadowCascades     = 4;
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
    Math::Vec4 u_ShadowParams                  {};   // offset 1088
    Math::Vec4 u_ShadowAtlasTexel              {};   // offset 1104
    Math::Vec4 u_ShadowFade                    {};   // offset 1120
    Math::Vec4 u_ShadowCasterLight             {};   // offset 1136
    Math::Vec4 u_ShadowCasterBias              {};   // offset 1152
    Math::Vec4 u_CascadeSpheres[kMaxShadowCascades] {};   // offset 1168
    Math::Mat4 u_ShadowMatrix  [kMaxShadowCascades] {};   // offset 1232
    Math::Vec4 u_EnvironmentSH[9] {}; // packed RGB, w = enabled / cos yaw / sin yaw
    Math::Vec4 u_ReflectionParams {}; // rotation cosine/sine, max LOD, vertical orientation
    Math::Vec4 u_ReflectionGain {};
};
static_assert(offsetof(LightConstantsLayout, u_ReflectionParams) == 1632);
static_assert(offsetof(LightConstantsLayout, u_EnvironmentSH) == 1488);
static_assert(sizeof(LightConstantsLayout) == 1664, "LightConstants std140 layout");
static_assert(offsetof(LightConstantsLayout, u_ShadowParams)   == 1088, "u_ShadowParams offset");
static_assert(offsetof(LightConstantsLayout, u_CascadeSpheres) == 1168, "u_CascadeSpheres offset");
static_assert(offsetof(LightConstantsLayout, u_ShadowMatrix)   == 1232, "u_ShadowMatrix offset");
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
