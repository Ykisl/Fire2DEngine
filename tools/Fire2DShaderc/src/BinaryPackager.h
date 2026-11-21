#pragma once

#include "ShaderAST.h"
#include "SpirvCompiler.h"

#include "Fire2D/IO/Shader/ShaderData.h"

#include <expected>
#include <string>
#include <vector>

namespace Fire2D::Shaderc {

struct PackError { std::string message; };

// Собирает данные шейдера: каждый pass - (variants × targets), HLSL → SPIR-V →
// GLSL ES 3.00 / MSL / HLSL / DXIL, отражение MaterialConstants и вершинного входа.
//
// На входе - уже распарсенный AST + InitGlslang() уже сделан вызывающим.
std::expected<IO::ShaderData, PackError>
BuildShaderData(const ShaderAsset& asset);

// BuildShaderData + IO::WriteShaderData - байты .fgs.
std::expected<std::vector<uint8_t>, PackError>
PackShaderBinary(const ShaderAsset& asset);

} // namespace Fire2D::Shaderc
