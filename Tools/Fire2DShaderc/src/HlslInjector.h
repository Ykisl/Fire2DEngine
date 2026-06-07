#pragma once

#include "ShaderAST.h"
#include <string>

namespace Fire2D::Shaderc {

// Собирает HLSL-prefix из AST: cbuffer'ы для built-ins и properties +
// Texture2D/SamplerState декларации. Этот prefix вставляется ПЕРЕД
// пользовательским кодом hlslprogram до компиляции в SPIR-V.
//
// Результат — готовый строкой полный HLSL, который можно отдавать glslang.
//
//   FullHlsl = BuildHlslPrefix(asset) + program.source
std::string BuildHlslPrefix(const ShaderAsset& asset);

} // namespace Fire2D::Shaderc
