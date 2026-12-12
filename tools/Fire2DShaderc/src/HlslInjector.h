#pragma once

#include "ShaderAST.h"
#include <iosfwd>
#include <string>
#include <string_view>

namespace Fire2D::Shaderc {

// Собирает HLSL-prefix из AST: cbuffer'ы для built-ins и properties +
// Texture2D/SamplerState декларации. Этот prefix вставляется ПЕРЕД
// пользовательским кодом hlslprogram до компиляции в SPIR-V.
//
// Результат - готовый строкой полный HLSL, который можно отдавать glslang.
//
//   FullHlsl = BuildHlslPrefix(asset, pass.program.source) + program.source
//
// `passSource` нужен для conditional-инжекции InstanceConstants cbuffer (b2):
// блок добавляется только если пользовательский HLSL ссылается на
// `InstanceConstants` или `u_InstanceModels` (GPU instancing, Phase 2).
// Это позволяет не тратить UBO-binding на шейдерах без instancing-а.
// Пустая `passSource` (legacy callers) - блок не инжектируется.
std::string BuildHlslPrefix(const ShaderAsset& asset, std::string_view passSource = {});

// True если пользовательский HLSL ссылается на InstanceConstants (cbuffer name)
// или u_InstanceModels (поле). Для conditional UBO-инжекции.
bool NeedsInstanceConstants(std::string_view passSource);

// Нужен ли инжект по ссылкам в тексте (имена функций / полей).
bool NeedsCameraDepthHelpers(std::string_view passSource);   // LinearEyeDepth / Linear01Depth
bool NeedsLightConstants(std::string_view passSource);       // GetLight / SampleAmbient / u_Light* / тени
bool NeedsSpaceHelpers(std::string_view passSource);         // ObjectToWorldNormal / GetWorldSpaceViewDir
bool NeedsShadowMap(std::string_view passSource);            // GetLight( / MainLightShadow - выборка тени
bool NeedsAmbientOcclusion(std::string_view passSource);     // GetAmbientOcclusion - экранный AO

// Части префикса, общие для растровых шейдеров и трассировки лучей. reg -
// регистр cbuffer'а в синтаксисе HLSL: "b0" или "b0, space1".
void AppendPrecisionAliases(std::ostream& o);
void AppendEngineConstants(std::ostream& o, std::string_view reg);
void AppendCameraDepthHelpers(std::ostream& o);
void AppendSpaceHelpers(std::ostream& o);
// shadowMapSlot >= 0 - карта теней (_ShadowMap + сравнивающий сэмплер) в
// регистре t/s shadowMapSlot и выборка её в GetLight; < 0 - без неё
// (трассировка лучей: тени - лучами), shadowAttenuation = 1.
void AppendLightConstants(std::ostream& o, std::string_view reg, int shadowMapSlot = -1);

// Карта теней - текстура движка (Graphics::SetGlobalTexture), не свойство
// материала: регистр t/s - сразу за Texture2D-свойствами шейдера. Packager
// пишет её в таблицу sampler'ов pass'а, если тот освещаемый.
inline constexpr const char* kShadowMapName = "_ShadowMap";
int ShadowMapSlot(const ShaderAsset& asset);

// Экранный AO - текстура движка (Graphics::kAmbientOcclusionTextureName): регистр
// t/s - за Texture2D-свойствами и картой теней (если она у pass'а есть).
inline constexpr const char* kAmbientOcclusionName = "_ScreenSpaceOcclusionTexture";
int ForwardPlusSlot(const ShaderAsset& asset, std::string_view passSource);
bool NeedsEnvironmentMaps(const ShaderAsset& asset, std::string_view passSource);
int AmbientOcclusionSlot(const ShaderAsset& asset, std::string_view passSource);

} // namespace Fire2D::Shaderc
