// SPIR-V → разные target-языки через SPIRV-Cross.
//
// Стратегия (на все targets):
//   • Все uniform-блоки эмитим как настоящие UBO/cbuffer.
//     Имена полей сохраняются (u_ViewProj, _Tint, ...).
//   • Separate Texture2D + SamplerState - объединяем в комбинированные
//     samplers через build_combined_image_samplers() (нужно для GLSL/MSL).
//   • Binding-номера UBO и samplers расставляются по фиксированной схеме:
//        binding=0  → EngineConstants
//        binding=1  → MaterialConstants
//        binding=2..→ samplers (по порядку Texture2D-properties)
//
// Vulkan / Metal / D3D полностью поддерживают эту схему через descriptor sets
// и register'ы. GLSL ES 3.00 - особый случай, в нём биндинги уровня namespace
// связываются программно через glUniformBlockBinding (см. GLES3Device).

#include "SpirvTranspiler.h"

#include <spirv_glsl.hpp>
#include <spirv_hlsl.hpp>
#include <spirv_msl.hpp>

#include <algorithm>
#include <cstring>

namespace Fire2D::Shaderc {

namespace {

// Назначить binding для каждого UBO. SPIRV-Cross сохраняет имя блока в
// `get_name(ubo.base_type_id)` - мы это используем для опознавания
// engine vs material блоков.
void AssignUboBindings(spirv_cross::Compiler& c,
                       const spirv_cross::ShaderResources& res)
{
    uint32_t fallback = 0;
    for (const auto& ubo : res.uniform_buffers) {
        const std::string typeName = c.get_name(ubo.base_type_id);
        uint32_t binding = 0;
        if      (typeName == "EngineConstants")   binding = 0;
        else if (typeName == "MaterialConstants") binding = 1;
        else                                       binding = 2 + fallback++;
        c.set_decoration(ubo.id, spv::DecorationBinding, binding);
        c.set_decoration(ubo.id, spv::DecorationDescriptorSet, 0);
    }
}

// После build_combined_image_samplers SPIRV-Cross создаёт новые resource'ы
// для каждой пары (texture, sampler). Назначаем им последовательные
// текстурные юниты с 0 (= регистр t/s в HLSL, см. WriteSamplerBindings).
void AssignSamplerBindings(spirv_cross::CompilerGLSL& c)
{
    auto samplers = c.get_combined_image_samplers();
    uint32_t unit = 0;
    std::vector<std::string> usedNames;
    for (const auto& s : samplers) {
        c.set_decoration(s.combined_id, spv::DecorationBinding, unit);
        c.set_decoration(s.combined_id, spv::DecorationDescriptorSet, 0);

        // Имя combined-sampler'а = имя texture-property: runtime биндит юнит по
        // нему (Material → SetInt(name)). Texture2D, которую шейдер и сэмплит,
        // и читает через Load, даёт ВТОРУЮ пару (texture, dummy-sampler) - ей
        // суффикс, чтобы GLSL не получил два uniform'а с одним именем (такую
        // текстуру читай одним способом: Load-пара останется непривязанной).
        const std::string& imageName = c.get_name(s.image_id);
        if (!imageName.empty()) {
            std::string name = imageName;
            if (std::find(usedNames.begin(), usedNames.end(), name) != usedNames.end())
                name += "_fetch";
            usedNames.push_back(name);
            c.set_name(s.combined_id, name);
        }
        ++unit;
    }
}

// Согласовать имена inter-stage varyings. GLSL ES 3.00 не поддерживает
// `layout(location)` для varyings между VS и FS - они matched по имени.
// SPIRV-Cross эмитирует разные имена для VS-outputs и FS-inputs (тот же
// баг возникает в MSL/HLSL backend'ах), переименуем оба в одинаковые v2f_N.
void RenameInterfaceVaryings(spirv_cross::Compiler& c,
                             const spirv_cross::ShaderResources& res)
{
    const spv::ExecutionModel stage = c.get_execution_model();
    if (stage == spv::ExecutionModelVertex) {
        uint32_t i = 0;
        for (const auto& v : res.stage_outputs) c.set_name(v.id, "v2f_" + std::to_string(i++));
    } else if (stage == spv::ExecutionModelFragment) {
        uint32_t i = 0;
        for (const auto& v : res.stage_inputs)  c.set_name(v.id, "v2f_" + std::to_string(i++));
    }
}

} // namespace

// =========================================================================
// GLSL ES 3.00 - основной runtime-таргет
// =========================================================================

std::expected<std::string, SpirvError>
TranspileSpirvToGlslES300(const SpirvBlob& spirv) {
    try {
        spirv_cross::CompilerGLSL compiler(spirv.code);
        // texelFetch в GLSL ES 3.00 требует sampler2D: HLSL Texture2D.Load без
        // своего SamplerState получает dummy-sampler (до combined-сборки).
        compiler.build_dummy_sampler_for_combined_images();
        compiler.build_combined_image_samplers();

        const auto res = compiler.get_shader_resources();
        AssignUboBindings(compiler, res);
        AssignSamplerBindings(compiler);
        RenameInterfaceVaryings(compiler, res);

        spirv_cross::CompilerGLSL::Options opts;
        opts.version          = 300;
        opts.es               = true;
        opts.vulkan_semantics = false;
        opts.flatten_multidimensional_arrays = false;
        compiler.set_common_options(opts);

        std::string out = compiler.compile();
        if (out.empty()) {
            return std::unexpected(SpirvError{ "SPIRV-Cross produced empty GLSL ES 3.00" });
        }
        return out;
    } catch (const std::exception& e) {
        return std::unexpected(SpirvError{ std::string("GLSL ES 3.00: ") + e.what() });
    }
}

// =========================================================================
// MSL - Metal Shading Language (iOS/macOS)
// =========================================================================

std::expected<std::string, SpirvError>
TranspileSpirvToMsl(const SpirvBlob& spirv) {
    try {
        spirv_cross::CompilerMSL compiler(spirv.code);
        // Metal требует combined samplers - иначе output невалиден.
        compiler.build_combined_image_samplers();

        const auto res = compiler.get_shader_resources();
        AssignUboBindings(compiler, res);
        // MSL имеет свой sampler binding API через CompilerMSL - нам хватает
        // дефолтного маппинга. RenameInterfaceVaryings не нужен (MSL matched
        // по location/индексам в struct), но не повредит.

        spirv_cross::CompilerMSL::Options opts;
        opts.platform = spirv_cross::CompilerMSL::Options::macOS;
        opts.msl_version = spirv_cross::CompilerMSL::Options::make_msl_version(2, 0, 0);
        compiler.set_msl_options(opts);

        std::string out = compiler.compile();
        if (out.empty()) {
            return std::unexpected(SpirvError{ "SPIRV-Cross produced empty MSL" });
        }
        return out;
    } catch (const std::exception& e) {
        return std::unexpected(SpirvError{ std::string("MSL: ") + e.what() });
    }
}

// =========================================================================
// HLSL - Direct3D 11+
// =========================================================================

std::expected<std::string, SpirvError>
TranspileSpirvToHlsl(const SpirvBlob& spirv) {
    try {
        spirv_cross::CompilerHLSL compiler(spirv.code);
        // HLSL имеет отдельные Texture2D + SamplerState - нативная модель.
        // Combined samplers НЕ нужны.

        const auto res = compiler.get_shader_resources();
        AssignUboBindings(compiler, res);

        spirv_cross::CompilerHLSL::Options opts;
        opts.shader_model = 50; // SM 5.0 - соответствует тому, что генерит DXC по умолчанию
        compiler.set_hlsl_options(opts);

        std::string out = compiler.compile();
        if (out.empty()) {
            return std::unexpected(SpirvError{ "SPIRV-Cross produced empty HLSL" });
        }
        return out;
    } catch (const std::exception& e) {
        return std::unexpected(SpirvError{ std::string("HLSL: ") + e.what() });
    }
}

// =========================================================================
// Vulkan - raw SPIR-V байты (без транспила)
// =========================================================================

std::vector<uint8_t> EmitSpirvBytes(const SpirvBlob& spirv) {
    // SPIR-V - массив u32 в LE-порядке. Запишем как байты для бинарной
    // упаковки. На целевой системе loader сделает обратный memcpy.
    std::vector<uint8_t> out(spirv.code.size() * 4);
    for (size_t i = 0; i < spirv.code.size(); ++i) {
        const uint32_t w = spirv.code[i];
        out[i*4 + 0] = (uint8_t)(w);
        out[i*4 + 1] = (uint8_t)(w >> 8);
        out[i*4 + 2] = (uint8_t)(w >> 16);
        out[i*4 + 3] = (uint8_t)(w >> 24);
    }
    return out;
}

} // namespace Fire2D::Shaderc
