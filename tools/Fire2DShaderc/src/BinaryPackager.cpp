// .shader → IO::ShaderData → .fgs (запись - общая с движком, IO::WriteShaderData).
//
// Что делаем для каждого pass:
//   1. Сгенерить полный HLSL: BuildHlslPrefix(asset) + program.source
//   2. Для каждого variant (комбинация keyword'ов из multi_compile групп):
//      • Скомпилировать vertex stage HLSL → SPIR-V
//      • Скомпилировать fragment stage HLSL → SPIR-V
//      • Транспилировать оба в GLSL ES 3.00
//      • На fragment SPIR-V - рефлексия MaterialConstants UBO
//      • Записать в blob target GLSL_ES_300
//   3. Sample bindings: Texture2D-properties в порядке объявления, slot=2+i
//   4. Render state: строки .shader → RHI-перечисления

#include "BinaryPackager.h"

#include "HlslInjector.h"
#include "HlslPreprocessor.h"
#include "ShaderReflection.h"
#include "SpirvTranspiler.h"
#include "DxilCompiler.h"

#include "Fire2D/IO/Shader/ShaderSerialization.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <iostream>

namespace Fire2D::Shaderc {

namespace {

// -------------------------------------------------------------------------
// Мэппинг строк render state → RHI-перечисления. Парсер хранит их строками.
// -------------------------------------------------------------------------

std::string LowerStr(std::string_view v) {
    std::string r(v);
    for (auto& c : r) c = (char)std::tolower((unsigned char)c);
    return r;
}

std::expected<RHI::BlendFactor, PackError>
MapBlendFactor(std::string_view s) {
    using F = RHI::BlendFactor;
    const std::string k = LowerStr(s);
    if (k == "zero")             return F::Zero;
    if (k == "one")              return F::One;
    if (k == "srcalpha")         return F::SrcAlpha;
    if (k == "oneminussrcalpha") return F::OneMinusSrcAlpha;
    if (k == "dstalpha")         return F::DstAlpha;
    if (k == "oneminusdstalpha") return F::OneMinusDstAlpha;
    if (k == "srccolor")         return F::SrcColor;
    if (k == "oneminussrccolor") return F::OneMinusSrcColor;
    if (k == "dstcolor")         return F::DstColor;
    if (k == "oneminusdstcolor") return F::OneMinusDstColor;
    return std::unexpected(PackError{ "unknown blend factor: " + std::string(s) });
}

std::expected<RHI::BlendOp, PackError>
MapBlendOp(std::string_view s) {
    using O = RHI::BlendOp;
    const std::string k = LowerStr(s);
    if (k == "add")                                return O::Add;
    if (k == "sub"    || k == "subtract")          return O::Subtract;
    if (k == "revsub" || k == "reversesubtract")   return O::ReverseSubtract;
    if (k == "min")                                return O::Min;
    if (k == "max")                                return O::Max;
    return std::unexpected(PackError{ "unknown blend op: " + std::string(s) });
}

std::expected<RHI::CullMode, PackError>
MapCullMode(std::string_view s) {
    using M = RHI::CullMode;
    const std::string k = LowerStr(s);
    if (k == "off")   return M::Off;
    if (k == "front") return M::Front;
    if (k == "back")  return M::Back;
    return std::unexpected(PackError{ "unknown cull mode: " + std::string(s) });
}

std::expected<RHI::CompareOp, PackError>
MapCompareOp(std::string_view s) {
    using C = RHI::CompareOp;
    const std::string k = LowerStr(s);
    if (k == "never")        return C::Never;
    if (k == "less")         return C::Less;
    if (k == "lessequal")    return C::LessEqual;
    if (k == "equal")        return C::Equal;
    if (k == "notequal")     return C::NotEqual;
    if (k == "greaterequal") return C::GreaterEqual;
    if (k == "greater")      return C::Greater;
    if (k == "always")       return C::Always;
    return std::unexpected(PackError{ "unknown compare op: " + std::string(s) });
}

std::expected<RHI::StencilOp, PackError>
MapStencilOp(std::string_view s) {
    using S = RHI::StencilOp;
    const std::string k = LowerStr(s);
    if (k == "keep")           return S::Keep;
    if (k == "zero")           return S::Zero;
    if (k == "replace")        return S::Replace;
    if (k == "incrementclamp"
     || k == "incrsat"
     || k == "incr")           return S::IncrementClamp;
    if (k == "decrementclamp"
     || k == "decrsat"
     || k == "decr")           return S::DecrementClamp;
    if (k == "invert")         return S::Invert;
    if (k == "incrementwrap"
     || k == "incrwrap")       return S::IncrementWrap;
    if (k == "decrementwrap"
     || k == "decrwrap")       return S::DecrementWrap;
    return std::unexpected(PackError{ "unknown stencil op: " + std::string(s) });
}

// -------------------------------------------------------------------------
// AST → данные шейдера
// -------------------------------------------------------------------------

IO::ShaderProperty MakeProperty(const ShaderProperty& p) {
    using T = IO::ShaderProperty::Type;
    IO::ShaderProperty out;
    out.name        = p.name;
    out.displayName = p.displayName;
    out.type        = T(uint8_t(p.type));
    if (p.type == PropertyType::Range) {
        out.rangeMin = p.rangeMin;
        out.rangeMax = p.rangeMax;
    }
    switch (p.type) {
        case PropertyType::Float:
        case PropertyType::Range:
            if (auto* f = std::get_if<float>(&p.defaultValue.value)) out.defaultValue.fValue = *f;
            break;
        case PropertyType::Color:
        case PropertyType::Vector:
            if (auto* t = std::get_if<Vec4Lit>(&p.defaultValue.value))
                out.defaultValue.vValue = { t->x, t->y, t->z, t->w };
            break;
        case PropertyType::Texture2D:
            if (auto* sp = std::get_if<std::string>(&p.defaultValue.value)) out.defaultValue.sValue = *sp;
            if (p.textureOpts) {
                using O = IO::ShaderTextureOptions;
                O o;
                o.filter = p.textureOpts->filter == TextureOptions::Filter::Nearest ? O::Filter::Nearest
                                                                                    : O::Filter::Linear;
                switch (p.textureOpts->wrap) {
                    case TextureOptions::Wrap::ClampToEdge:    o.wrap = O::Wrap::ClampToEdge; break;
                    case TextureOptions::Wrap::Repeat:         o.wrap = O::Wrap::Repeat; break;
                    case TextureOptions::Wrap::MirroredRepeat: o.wrap = O::Wrap::MirroredRepeat; break;
                }
                o.mipmaps = p.textureOpts->mipmaps;
                out.textureOpts = o;
            }
            break;
    }
    return out;
}

std::expected<IO::ShaderRenderState, PackError>
MakeRenderState(const RenderStateAST& rs) {
    IO::ShaderRenderState out;
    // ---- blend ----
    // blendop валидируем ВСЕГДА когда он указан - даже если blend выключен,
    // иначе typo в op-токене blend-off pass'а проглатывается молча. Unity-parity:
    // blendop без blend не имеет эффекта (op не сохраняется), но это footgun -
    // автор, портящий Unity-шейдер, ждёт что blendop включит смешивание -> warning.
    if (rs.blend.opSpecified) {
        if (auto oc = MapBlendOp(rs.blend.opColor); !oc) return std::unexpected(oc.error());
        if (auto oa = MapBlendOp(rs.blend.opAlpha); !oa) return std::unexpected(oa.error());
        if (!rs.blend.enabled)
            std::cerr << "warning: 'blendop' has no effect without 'blend' in the same pass - op ignored\n";
    }
    out.blend.enabled = rs.blend.enabled;
    if (rs.blend.enabled) {
        auto sc = MapBlendFactor(rs.blend.srcColor); if (!sc) return std::unexpected(sc.error());
        auto dc = MapBlendFactor(rs.blend.dstColor); if (!dc) return std::unexpected(dc.error());
        auto sa = MapBlendFactor(rs.blend.srcAlpha); if (!sa) return std::unexpected(sa.error());
        auto da = MapBlendFactor(rs.blend.dstAlpha); if (!da) return std::unexpected(da.error());
        auto oc = MapBlendOp(rs.blend.opColor);      if (!oc) return std::unexpected(oc.error());
        auto oa = MapBlendOp(rs.blend.opAlpha);      if (!oa) return std::unexpected(oa.error());
        out.blend.srcColor = *sc; out.blend.dstColor = *dc;
        out.blend.srcAlpha = *sa; out.blend.dstAlpha = *da;
        out.blend.opColor  = *oc; out.blend.opAlpha  = *oa;
    }
    // ---- cull ----
    auto cull = MapCullMode(rs.cull.mode); if (!cull) return std::unexpected(cull.error());
    out.cull = *cull;
    // ---- depth ----
    if (rs.depth.zwrite) out.depthWrite = *rs.depth.zwrite;
    if (rs.depth.ztest) {
        auto c = MapCompareOp(*rs.depth.ztest); if (!c) return std::unexpected(c.error());
        out.depthTest = *c;
    }
    // ---- stencil (front == back) ----
    if (rs.stencil.present) {
        auto cmp  = MapCompareOp(rs.stencil.compare.value_or("Always"));
        if (!cmp)  return std::unexpected(cmp.error());
        auto pop  = MapStencilOp(rs.stencil.passOp.value_or("Keep"));
        if (!pop)  return std::unexpected(pop.error());
        auto fop  = MapStencilOp(rs.stencil.failOp.value_or("Keep"));
        if (!fop)  return std::unexpected(fop.error());
        auto zfop = MapStencilOp(rs.stencil.depthFailOp.value_or("Keep"));
        if (!zfop) return std::unexpected(zfop.error());
        out.stencil.enabled   = true;
        out.stencil.reference = uint8_t(rs.stencil.reference.value_or(0));
        out.stencil.readMask  = uint8_t(rs.stencil.readMask.value_or(0xFF));
        out.stencil.writeMask = uint8_t(rs.stencil.writeMask.value_or(0xFF));
        out.stencil.front.compare     = *cmp;
        out.stencil.front.passOp      = *pop;
        out.stencil.front.failOp      = *fop;
        out.stencil.front.depthFailOp = *zfop;
        out.stencil.back              = out.stencil.front;
    }
    return out;
}

// Имена + slot'ы текстур-самплеров в порядке Texture2D-properties.
// Slot = index = номер регистра t/s в HLSL (GL: текстурный юнит; D3D12: слот
// таблицы SRV/сэмплеров) - см. AssignSamplerBindings в SpirvTranspiler.
std::vector<IO::ShaderSamplerBinding> MakeSamplerBindings(const ShaderAsset& asset, std::string_view passSource) {
    std::vector<IO::ShaderSamplerBinding> out;
    for (const auto& p : asset.properties)
        if (p.type == PropertyType::Texture2D) out.push_back({ p.name, uint32_t(out.size()) });
    // Освещаемый pass: карта теней движка - следующий регистр (ShadowMapSlot).
    if (NeedsShadowMap(passSource)) out.push_back({ kShadowMapName, uint32_t(out.size()) });
    // Экранный AO - за ней (AmbientOcclusionSlot).
    if (NeedsAmbientOcclusion(passSource)) out.push_back({ kAmbientOcclusionName, uint32_t(out.size()) });
    if (NeedsEnvironmentMaps(asset,passSource)) {
        out.push_back({ "_EnvironmentGGX", uint32_t(out.size()) });
        out.push_back({ "_EnvironmentBRDF", uint32_t(out.size()) });
    }
    if (const int slot = ForwardPlusSlot(asset,passSource); slot >= 0)
        out.push_back({ "_ForwardLights", uint32_t(slot) });
    return out;
}

// Собрать все non-"_" keyword'ы из всех multi_compile-групп pass'а.
// Порядок = bit position в keywordMask. Уникальность - по имени; если один
// keyword встречается в нескольких группах (странно, но возможно), он
// получает один и тот же bit.
std::vector<std::string> CollectKeywords(const ShaderPass& pass) {
    std::vector<std::string> out;
    for (const auto& g : pass.program.variants) {
        for (const auto& k : g.keywords) {
            if (k.empty() || k == "_") continue;
            if (std::find(out.begin(), out.end(), k) == out.end()) {
                out.push_back(k);
            }
        }
    }
    return out;
}

// -------------------------------------------------------------------------
// Компиляция одного pass'а в blob'ы под GLES3 target (MVP: один variant).
// -------------------------------------------------------------------------

// Hot-reload deps собирает packager поверх (по всем pass'ам).
// MVP: один глобальный набор deps на shader (passes share одни .hlsli обычно).
struct PackContext {
    std::vector<std::string> hotReloadDeps;
};

std::expected<void, PackError>
PackPassVariants(IO::ShaderPass& out, const ShaderAsset& asset, const ShaderPass& pass,
                 PackContext& packCtx)
{
    // 1. Препроцессим include'ы (#include "*.hlsli") относительно .shader-файла.
    auto preprocessed = PreprocessHlslIncludes(pass.program.source, asset.sourcePath);
    if (!preprocessed) {
        return std::unexpected(PackError{ "preprocess: " + preprocessed.error().message });
    }
    // Собираем deps для hot-reload metadata.
    for (const auto& d : preprocessed->includedFiles) {
        if (std::find(packCtx.hotReloadDeps.begin(), packCtx.hotReloadDeps.end(), d)
            == packCtx.hotReloadDeps.end()) {
            packCtx.hotReloadDeps.push_back(d);
        }
    }
    // 2. Дальше - обычный pipeline: HLSL prefix (built-ins + properties) +
    //    препроцессированный пользовательский код.
    const std::string hlsl = BuildHlslPrefix(asset, preprocessed->source) + preprocessed->source;

    // Reflection одинакова для всех вариантов pass'а (структура свободных
    // переменных не зависит от #define'ов). Берём из baseline'а.
    auto baselineSpv = CompileHlslToSpirv(hlsl, SpirvStage::Fragment,
                                          pass.program.fragmentEntry,
                                          /*defines*/{}, asset.sourcePath);
    if (!baselineSpv) {
        return std::unexpected(PackError{ "FS baseline: " + baselineSpv.error().message });
    }
    auto reflect = ExtractMaterialUbo(*baselineSpv);
    if (!reflect) return std::unexpected(PackError{ "reflection: " + reflect.error().message });

    // Vertex layout берём из VS-стадии baseline'а (variants отличаются только
    // фрагментным поведением через #ifdef, vertex inputs одинаковы).
    auto vsBaseline = CompileHlslToSpirv(hlsl, SpirvStage::Vertex,
                                          pass.program.vertexEntry,
                                          /*defines*/{}, asset.sourcePath);
    if (!vsBaseline) {
        return std::unexpected(PackError{ "VS baseline: " + vsBaseline.error().message });
    }
    auto vertexLayout = ExtractVertexLayout(*vsBaseline);
    if (!vertexLayout) {
        return std::unexpected(PackError{ "vertex layout: " + vertexLayout.error().message });
    }

    out.materialUboSize = reflect->totalSize;
    for (const auto& f : reflect->fields) out.materialFields.push_back({ f.name, f.type, f.offset, f.size });
    out.samplers     = MakeSamplerBindings(asset, preprocessed->source);
    out.vertexLayout = *vertexLayout;

    // ---- Keywords list (bit ↔ name mapping) ----
    const auto keywords = CollectKeywords(pass);
    if (keywords.size() > 63) {
        return std::unexpected(PackError{
            "too many keywords (" + std::to_string(keywords.size()) +
            "), max 63 - keyword mask is u64"
        });
    }
    out.keywords = keywords;

    // ---- Variants: 2^N комбинаций ----
    const uint64_t variantCount = (uint64_t)1 << keywords.size();

    for (uint64_t mask = 0; mask < variantCount; ++mask) {
        // Собрать defines для этой комбинации.
        std::vector<std::string> defines;
        for (size_t i = 0; i < keywords.size(); ++i) {
            if (mask & ((uint64_t)1 << i)) defines.push_back(keywords[i]);
        }

        auto vsSpv = CompileHlslToSpirv(hlsl, SpirvStage::Vertex,
                                        pass.program.vertexEntry,
                                        defines, asset.sourcePath);
        if (!vsSpv) {
            return std::unexpected(PackError{
                "VS variant 0x" + std::to_string(mask) + ": " + vsSpv.error().message });
        }
        auto fsSpv = CompileHlslToSpirv(hlsl, SpirvStage::Fragment,
                                        pass.program.fragmentEntry,
                                        defines, asset.sourcePath);
        if (!fsSpv) {
            return std::unexpected(PackError{
                "FS variant 0x" + std::to_string(mask) + ": " + fsSpv.error().message });
        }

        // -------- Транспиляция во все targets --------
        // Если конкретный target упал - логируем, но продолжаем (рантайм
        // просто не сможет его выбрать). Архитектурно у нас 4 канонических
        // target'а: GLES3 (runtime сейчас), SPIR-V (Vulkan), MSL (Metal),
        // HLSL (D3D11).
        std::vector<IO::ShaderProgramBlobs> blobs;

        auto addText = [&](IO::ShaderBinaryTarget t,
                           const std::string& vs, const std::string& fs) {
            IO::ShaderProgramBlobs b;
            b.target = t;
            b.vertex.assign(vs.begin(), vs.end());
            b.fragment.assign(fs.begin(), fs.end());
            blobs.push_back(std::move(b));
        };

        if (auto vs = TranspileSpirvToGlslES300(*vsSpv), fs = TranspileSpirvToGlslES300(*fsSpv);
            vs && fs) {
            addText(IO::ShaderBinaryTarget::GLSL_ES_300, *vs, *fs);
        }
        if (auto vs = TranspileSpirvToMsl(*vsSpv), fs = TranspileSpirvToMsl(*fsSpv);
            vs && fs) {
            addText(IO::ShaderBinaryTarget::MSL, *vs, *fs);
        }
        if (auto vs = TranspileSpirvToHlsl(*vsSpv), fs = TranspileSpirvToHlsl(*fsSpv);
            vs && fs) {
            addText(IO::ShaderBinaryTarget::HLSL, *vs, *fs);
        }
        // Vulkan: raw SPIR-V байты.
        {
            IO::ShaderProgramBlobs b;
            b.target   = IO::ShaderBinaryTarget::SPIRV;
            b.vertex   = EmitSpirvBytes(*vsSpv);
            b.fragment = EmitSpirvBytes(*fsSpv);
            blobs.push_back(std::move(b));
        }
        // Direct3D 12: DXIL из того же HLSL через DXC. Ошибка DXC - ошибка сборки
        // (шейдер, который не соберёт D3D12-бэкенд, не должен всплыть в рантайме).
        // Нет DXC (не Windows) - цели просто нет.
        if (DxilCompilerAvailable()) {
            auto vs = CompileHlslToDxil(hlsl, SpirvStage::Vertex, pass.program.vertexEntry,
                                        defines, asset.sourcePath);
            if (!vs) return std::unexpected(PackError{
                "DXIL VS variant 0x" + std::to_string(mask) + ": " + vs.error().message });
            auto fs = CompileHlslToDxil(hlsl, SpirvStage::Fragment, pass.program.fragmentEntry,
                                        defines, asset.sourcePath);
            if (!fs) return std::unexpected(PackError{
                "DXIL FS variant 0x" + std::to_string(mask) + ": " + fs.error().message });
            IO::ShaderProgramBlobs b;
            b.target   = IO::ShaderBinaryTarget::DXIL;
            b.vertex   = std::move(*vs);
            b.fragment = std::move(*fs);
            blobs.push_back(std::move(b));
        }

        if (blobs.empty()) {
            return std::unexpected(PackError{
                "variant 0x" + std::to_string(mask) + ": no targets emitted" });
        }

        IO::ShaderVariant variant;
        variant.keywordMask    = mask;
        variant.blobsPerTarget = std::move(blobs);
        out.variants.push_back(std::move(variant));
    }

    return {};
}

} // namespace

// =========================================================================
// Entry
// =========================================================================

std::expected<IO::ShaderData, PackError>
BuildShaderData(const ShaderAsset& asset) {
    IO::ShaderData data;
    PackContext    packCtx;
    data.name = asset.name;
    for (const auto& p : asset.properties) data.properties.push_back(MakeProperty(p));
    for (const auto& ss : asset.subShaders) {
        IO::SubShader sub;
        for (const auto& [k, v] : ss.tags) sub.tags.emplace_back(k, v);
        for (const auto& p : ss.passes) {
            IO::ShaderPass pass;
            pass.name = p.name;
            pass.tags = p.tags;
            auto state = MakeRenderState(p.state);
            if (!state) return std::unexpected(state.error());
            pass.state = *state;
            auto packOk = PackPassVariants(pass, asset, p, packCtx);
            if (!packOk) return std::unexpected(packOk.error());
            sub.passes.push_back(std::move(pass));
        }
        data.subShaders.push_back(std::move(sub));
    }
    data.fallback = asset.fallback;
    // Hot-reload: абсолютный путь к source .shader на build-машине + .hlsli deps.
    // Runtime watch'ит эти файлы; на target machine они могут не существовать,
    // тогда hot-reload silently no-op.
    data.sourcePath    = asset.sourcePath;
    data.hotReloadDeps = std::move(packCtx.hotReloadDeps);
    return data;
}

std::expected<std::vector<uint8_t>, PackError>
PackShaderBinary(const ShaderAsset& asset) {
    auto data = BuildShaderData(asset);
    if (!data) return std::unexpected(data.error());
    return IO::WriteShaderData(*data);
}

} // namespace Fire2D::Shaderc
