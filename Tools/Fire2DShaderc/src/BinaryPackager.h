#pragma once

#include "ShaderAST.h"
#include "SpirvCompiler.h"

#include <expected>
#include <string>
#include <vector>

namespace Fire2D::Shaderc {

struct PackError { std::string message; };

// Собирает .shader.bin байты: парсит каждый pass на (variants × targets),
// гонит HLSL → SPIR-V → GLSL ES 3.00, рефлексирует MaterialConstants,
// сериализует всё по формату из Fire2D/Shading/ShaderBinary.h.
//
// На входе — уже распарсенный AST + InitGlslang() уже сделан вызывающим.
std::expected<std::vector<uint8_t>, PackError>
PackShaderBinary(const ShaderAsset& asset);

} // namespace Fire2D::Shaderc
