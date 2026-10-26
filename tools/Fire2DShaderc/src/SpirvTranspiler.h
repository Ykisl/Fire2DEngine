#pragma once

#include "SpirvCompiler.h"

#include <expected>
#include <string>
#include <vector>

namespace Fire2D::Shaderc {

// Транспилирует SPIR-V в GLSL ES 3.00 - основной таргет нашего GLES3-бэкенда.
std::expected<std::string, SpirvError>
TranspileSpirvToGlslES300(const SpirvBlob& spirv);

// SPIR-V → Metal Shading Language. Для iOS/macOS Metal-бэкенда.
std::expected<std::string, SpirvError>
TranspileSpirvToMsl(const SpirvBlob& spirv);

// SPIR-V → HLSL Shader Model 5.0. Для D3D11/D3D12 бэкендов. (Текстовый HLSL,
// финальная компиляция в DXBC/DXIL - задача fxc/dxc на target машине.)
std::expected<std::string, SpirvError>
TranspileSpirvToHlsl(const SpirvBlob& spirv);

// Raw SPIR-V байты - Vulkan-target эмиссия без транспила. Просто перепаковка
// u32-кодов в u8-массив (little-endian, как в формате SPIR-V).
std::vector<uint8_t> EmitSpirvBytes(const SpirvBlob& spirv);

} // namespace Fire2D::Shaderc
