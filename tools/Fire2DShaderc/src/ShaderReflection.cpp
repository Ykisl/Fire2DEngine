// SPIR-V reflection: достаём layout MaterialConstants UBO.
// Используем std140 offsets/sizes которые посчитал SPIRV-Cross.

#include "ShaderReflection.h"

#include <spirv_glsl.hpp>
#include <algorithm>

namespace Fire2D::Shaderc {

namespace {

std::expected<IO::ShaderUboField::Type, SpirvError>
ClassifyType(const spirv_cross::SPIRType& t) {
    using SerializedUboFieldType = IO::ShaderUboField::Type;
    if (t.basetype != spirv_cross::SPIRType::Float) {
        return std::unexpected(SpirvError{ "unsupported UBO field basetype (expected float)" });
    }
    if (t.columns > 1) {
        if (t.columns == 4 && t.vecsize == 4) return SerializedUboFieldType::Mat4;
        return std::unexpected(SpirvError{ "unsupported matrix type in UBO" });
    }
    switch (t.vecsize) {
        case 1: return SerializedUboFieldType::Float;
        case 2: return SerializedUboFieldType::Vec2;
        case 3: return SerializedUboFieldType::Vec3;
        case 4: return SerializedUboFieldType::Vec4;
    }
    return std::unexpected(SpirvError{ "unsupported vector size in UBO" });
}

} // namespace

namespace {

// SPIRType (Float, vecsize=N, columns=1) → RHI::VertexFormat. Возвращает
// Float32 как fallback для неподдерживаемых типов (вызывающий проверяет
// предположение и репортит).
RHI::VertexFormat ToVertexFormat(const spirv_cross::SPIRType& t) {
    if (t.basetype == spirv_cross::SPIRType::Float && t.columns == 1) {
        switch (t.vecsize) {
            case 1: return RHI::VertexFormat::Float32;
            case 2: return RHI::VertexFormat::Float32x2;
            case 3: return RHI::VertexFormat::Float32x3;
            case 4: return RHI::VertexFormat::Float32x4;
        }
    }
    return RHI::VertexFormat::Float32;
}

uint32_t VertexFormatBytes(RHI::VertexFormat f) {
    switch (f) {
        case RHI::VertexFormat::Float32:     return 4;
        case RHI::VertexFormat::Float32x2:   return 8;
        case RHI::VertexFormat::Float32x3:   return 12;
        case RHI::VertexFormat::Float32x4:   return 16;
        case RHI::VertexFormat::UInt8x4Norm: return 4;
        case RHI::VertexFormat::Int16x2Norm: return 4;
    }
    return 0;
}

} // namespace

std::expected<RHI::VertexLayout, SpirvError>
ExtractVertexLayout(const SpirvBlob& vertexSpirv) {
    spirv_cross::CompilerGLSL compiler(vertexSpirv.code);
    const auto resources = compiler.get_shader_resources();

    // Собираем (location, format) пары.
    struct AttrLoc { uint32_t location; RHI::VertexFormat format; };
    std::vector<AttrLoc> attrs;
    attrs.reserve(resources.stage_inputs.size());

    for (const auto& in : resources.stage_inputs) {
        const uint32_t loc = compiler.get_decoration(in.id, spv::DecorationLocation);
        const auto& t = compiler.get_type(in.type_id);
        attrs.push_back({ loc, ToVertexFormat(t) });
    }

    // Сортируем по location, чтобы offset'ы шли по возрастанию.
    std::sort(attrs.begin(), attrs.end(),
              [](const AttrLoc& a, const AttrLoc& b) { return a.location < b.location; });

    RHI::VertexLayout out;
    out.attributes.reserve(attrs.size());
    uint32_t cursor = 0;
    for (const auto& a : attrs) {
        const uint32_t sz = VertexFormatBytes(a.format);
        if (sz == 0) {
            return std::unexpected(SpirvError{
                "vertex input at location " + std::to_string(a.location) +
                " has unsupported type" });
        }
        out.attributes.push_back({ a.location, a.format, cursor });
        cursor += sz;
    }
    out.stride = cursor;
    return out;
}

std::expected<MaterialUboReflection, SpirvError>
ExtractMaterialUbo(const SpirvBlob& spirv) {
    spirv_cross::CompilerGLSL compiler(spirv.code);
    MaterialUboReflection out;

    for (const auto& ubo : compiler.get_shader_resources().uniform_buffers) {
        if (compiler.get_name(ubo.base_type_id) != "MaterialConstants") continue;

        const auto& blockType = compiler.get_type(ubo.base_type_id);
        out.totalSize = (uint32_t)compiler.get_declared_struct_size(blockType);

        for (uint32_t i = 0; i < blockType.member_types.size(); ++i) {
            UboField f;
            f.name   = compiler.get_member_name(ubo.base_type_id, i);
            f.offset = (uint32_t)compiler.type_struct_member_offset(blockType, i);
            f.size   = (uint32_t)compiler.get_declared_struct_member_size(blockType, i);

            const auto& memberType = compiler.get_type(blockType.member_types[i]);
            auto t = ClassifyType(memberType);
            if (!t) return std::unexpected(t.error());
            f.type = *t;

            out.fields.push_back(std::move(f));
        }
        break;
    }

    return out;
}

} // namespace Fire2D::Shaderc
