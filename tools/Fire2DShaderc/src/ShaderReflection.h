#pragma once

#include "SpirvCompiler.h"
#include "Fire2D/RHI/VertexTypes.h"
#include "Fire2D/IO/Shader/ShaderUboField.h"

#include <expected>
#include <string>
#include <vector>

namespace Fire2D::Shaderc {

struct UboField {
    std::string                     name;
    IO::ShaderUboField::Type        type;
    uint32_t                        offset; // байт от начала блока
    uint32_t                        size;   // размер в байтах
};

struct MaterialUboReflection {
    std::vector<UboField> fields;
    uint32_t              totalSize = 0;
};

// Извлекает layout MaterialConstants UBO из SPIR-V. Если в шейдере нет
// MaterialConstants (пустой properties без не-текстурных полей), возвращает
// пустой результат с totalSize=0.
//
// Samplers здесь не рефлексируются - их binding'и детерминированы порядком
// Texture2D-properties в AST (см. BinaryPackager).
std::expected<MaterialUboReflection, SpirvError>
ExtractMaterialUbo(const SpirvBlob& spirv);

// Извлекает vertex layout из VS-стадии SPIR-V. resources.stage_inputs даёт
// атрибуты с location'ами и SPIRType'ом; offset'ы и stride рассчитываются
// автоматически (tight pack по возрастанию location). Если пользователь
// хочет custom packing (padding, interleaved data) - может передать свой
// VertexLayout в Shader::Create как override.
std::expected<RHI::VertexLayout, SpirvError>
ExtractVertexLayout(const SpirvBlob& vertexSpirv);

} // namespace Fire2D::Shaderc
