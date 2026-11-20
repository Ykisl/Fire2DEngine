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
bool NeedsLightConstants(std::string_view passSource);       // GetLight / SampleAmbient / u_Light*
bool NeedsSpaceHelpers(std::string_view passSource);         // ObjectToWorldNormal / GetWorldSpaceViewDir

// Части префикса, общие для растровых шейдеров и трассировки лучей. reg -
// регистр cbuffer'а в синтаксисе HLSL: "b0" или "b0, space1".
void AppendPrecisionAliases(std::ostream& o);
void AppendEngineConstants(std::ostream& o, std::string_view reg);
void AppendCameraDepthHelpers(std::ostream& o);
void AppendSpaceHelpers(std::ostream& o);
void AppendLightConstants(std::ostream& o, std::string_view reg);

} // namespace Fire2D::Shaderc
