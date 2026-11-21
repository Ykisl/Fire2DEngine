// .shader → .fgs сериализация.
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
//   4. Записать render state мэппинг строк → enum'ы
//
// MVP: пока baseline variant (без keywords), полная multi_compile cartesian
// добавим в фазе 1.5+.

#include "BinaryPackager.h"

#include "HlslInjector.h"
#include "HlslPreprocessor.h"
#include "ShaderReflection.h"
#include "SpirvTranspiler.h"
#include "DxilCompiler.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <iostream>

namespace Fire2D::Shaderc {

namespace {

// -------------------------------------------------------------------------
// Byte writer - последовательная сериализация LE.
// -------------------------------------------------------------------------

struct BinWriter {
    std::vector<uint8_t> out;

    void Bytes(const void* p, size_t n) {
        const auto* b = static_cast<const uint8_t*>(p);
        out.insert(out.end(), b, b + n);
    }
    void U8 (uint8_t v) { out.push_back(v); }
    void U32(uint32_t v) {
        out.push_back((uint8_t)(v));
        out.push_back((uint8_t)(v >> 8));
        out.push_back((uint8_t)(v >> 16));
        out.push_back((uint8_t)(v >> 24));
    }
    void U64(uint64_t v) { U32((uint32_t)v); U32((uint32_t)(v >> 32)); }
    void F32(float v) {
        uint32_t bits;
        std::memcpy(&bits, &v, 4);
        U32(bits);
    }
    void Str(std::string_view s) {
        U32((uint32_t)s.size());
        Bytes(s.data(), s.size());
    }
};

// -------------------------------------------------------------------------
// Мэппинг строк render state → enum'ы. Парсер хранит их в string form;
// здесь приводим к нашим Serialized*-индексам.
// -------------------------------------------------------------------------

std::string LowerStr(std::string_view v) {
    std::string r(v);
    for (auto& c : r) c = (char)std::tolower((unsigned char)c);
    return r;
}

std::expected<Shading::SerializedBlendFactor, PackError>
MapBlendFactor(std::string_view s) {
    using F = Shading::SerializedBlendFactor;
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

std::expected<Shading::SerializedBlendOp, PackError>
MapBlendOp(std::string_view s) {
    using O = Shading::SerializedBlendOp;
    const std::string k = LowerStr(s);
    if (k == "add")                                return O::Add;
    if (k == "sub"    || k == "subtract")          return O::Subtract;
    if (k == "revsub" || k == "reversesubtract")   return O::ReverseSubtract;
    if (k == "min")                                return O::Min;
    if (k == "max")                                return O::Max;
    return std::unexpected(PackError{ "unknown blend op: " + std::string(s) });
}

std::expected<Shading::SerializedCullMode, PackError>
MapCullMode(std::string_view s) {
    using M = Shading::SerializedCullMode;
    const std::string k = LowerStr(s);
    if (k == "off")   return M::Off;
    if (k == "front") return M::Front;
    if (k == "back")  return M::Back;
    return std::unexpected(PackError{ "unknown cull mode: " + std::string(s) });
}

std::expected<Shading::SerializedCompareOp, PackError>
MapCompareOp(std::string_view s) {
    using C = Shading::SerializedCompareOp;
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

std::expected<Shading::SerializedStencilOp, PackError>
MapStencilOp(std::string_view s) {
    using S = Shading::SerializedStencilOp;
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
// Сериализация AST-частей
// -------------------------------------------------------------------------

void WriteProperty(BinWriter& w, const ShaderProperty& p) {
    w.Str(p.name);
    w.Str(p.displayName);
    w.U8((uint8_t)p.type);
    if (p.type == PropertyType::Range) {
        w.F32(p.rangeMin);
        w.F32(p.rangeMax);
    }
    // Default value (зависит от типа).
    switch (p.type) {
        case PropertyType::Float:
        case PropertyType::Range: {
            float v = 0;
            if (auto* f = std::get_if<float>(&p.defaultValue.value)) v = *f;
            w.F32(v);
            break;
        }
        case PropertyType::Color:
        case PropertyType::Vector: {
            Vec4Lit v{};
            if (auto* t = std::get_if<Vec4Lit>(&p.defaultValue.value)) v = *t;
            w.F32(v.x); w.F32(v.y); w.F32(v.z); w.F32(v.w);
            break;
        }
        case PropertyType::Texture2D: {
            std::string s;
            if (auto* sp = std::get_if<std::string>(&p.defaultValue.value)) s = *sp;
            w.Str(s);
            // Опциональный блок options (v8). hasOpts: 0/1, если 1 - 3 байта.
            if (p.textureOpts) {
                w.U8(1);
                w.U8((uint8_t)(p.textureOpts->filter == TextureOptions::Filter::Nearest
                               ? Shading::SerializedTextureFilter::Nearest
                               : Shading::SerializedTextureFilter::Linear));
                Shading::SerializedTextureWrap wrap = Shading::SerializedTextureWrap::ClampToEdge;
                switch (p.textureOpts->wrap) {
                    case TextureOptions::Wrap::ClampToEdge:    wrap = Shading::SerializedTextureWrap::ClampToEdge; break;
                    case TextureOptions::Wrap::Repeat:         wrap = Shading::SerializedTextureWrap::Repeat; break;
                    case TextureOptions::Wrap::MirroredRepeat: wrap = Shading::SerializedTextureWrap::MirroredRepeat; break;
                }
                w.U8((uint8_t)wrap);
                w.U8(p.textureOpts->mipmaps ? 1 : 0);
            } else {
                w.U8(0);
            }
            break;
        }
    }
}

std::expected<void, PackError>
WriteRenderState(BinWriter& w, const RenderStateAST& rs) {
    // ---- blend ----
    // blendop валидируем ВСЕГДА когда он указан - даже если blend выключен,
    // иначе typo в op-токене blend-off pass'а проглатывается молча. Unity-parity:
    // blendop без blend не имеет эффекта (op не сериализуется), но это footgun -
    // автор, портящий Unity-шейдер, ждёт что blendop включит смешивание -> warning.
    if (rs.blend.opSpecified) {
        if (auto oc = MapBlendOp(rs.blend.opColor); !oc) return std::unexpected(oc.error());
        if (auto oa = MapBlendOp(rs.blend.opAlpha); !oa) return std::unexpected(oa.error());
        if (!rs.blend.enabled)
            std::cerr << "warning: 'blendop' has no effect without 'blend' in the same pass - op ignored\n";
    }
    w.U8(rs.blend.enabled ? 1 : 0);
    if (rs.blend.enabled) {
        auto sc = MapBlendFactor(rs.blend.srcColor); if (!sc) return std::unexpected(sc.error());
        auto dc = MapBlendFactor(rs.blend.dstColor); if (!dc) return std::unexpected(dc.error());
        auto sa = MapBlendFactor(rs.blend.srcAlpha); if (!sa) return std::unexpected(sa.error());
        auto da = MapBlendFactor(rs.blend.dstAlpha); if (!da) return std::unexpected(da.error());
        w.U8((uint8_t)*sc); w.U8((uint8_t)*dc);
        w.U8((uint8_t)*sa); w.U8((uint8_t)*da);
        auto oc = MapBlendOp(rs.blend.opColor); if (!oc) return std::unexpected(oc.error());
        auto oa = MapBlendOp(rs.blend.opAlpha); if (!oa) return std::unexpected(oa.error());
        w.U8((uint8_t)*oc); w.U8((uint8_t)*oa);
    }
    // ---- cull ----
    {
        auto m = MapCullMode(rs.cull.mode); if (!m) return std::unexpected(m.error());
        w.U8((uint8_t)*m);
    }
    // ---- depth ----
    w.U8(rs.depth.zwrite.has_value() ? 1 : 0);
    if (rs.depth.zwrite) w.U8(*rs.depth.zwrite ? 1 : 0);

    w.U8(rs.depth.ztest.has_value() ? 1 : 0);
    if (rs.depth.ztest) {
        auto c = MapCompareOp(*rs.depth.ztest); if (!c) return std::unexpected(c.error());
        w.U8((uint8_t)*c);
    }
    // ---- stencil ----
    // Если stencil-блок не встретился - пишем флаг 0, остальные поля
    // пропускаем (reader так же поведёт).
    w.U8(rs.stencil.present ? 1 : 0);
    if (rs.stencil.present) {
        w.U8((uint8_t)rs.stencil.reference.value_or(0));
        w.U8((uint8_t)rs.stencil.readMask.value_or(0xFF));
        w.U8((uint8_t)rs.stencil.writeMask.value_or(0xFF));

        auto cmp  = MapCompareOp (rs.stencil.compare.value_or("Always"));
        if (!cmp)  return std::unexpected(cmp.error());
        auto pop  = MapStencilOp(rs.stencil.passOp.value_or("Keep"));
        if (!pop)  return std::unexpected(pop.error());
        auto fop  = MapStencilOp(rs.stencil.failOp.value_or("Keep"));
        if (!fop)  return std::unexpected(fop.error());
        auto zfop = MapStencilOp(rs.stencil.depthFailOp.value_or("Keep"));
        if (!zfop) return std::unexpected(zfop.error());

        w.U8((uint8_t)*cmp);
        w.U8((uint8_t)*pop);
        w.U8((uint8_t)*fop);
        w.U8((uint8_t)*zfop);
    }

    return {};
}

void WriteUboReflection(BinWriter& w, const MaterialUboReflection& r) {
    w.U32(r.totalSize);
    w.U32((uint32_t)r.fields.size());
    for (const auto& f : r.fields) {
        w.Str(f.name);
        w.U8((uint8_t)f.type);
        w.U32(f.offset);
        w.U32(f.size);
    }
}

Shading::SerializedVertexFormat ToSerializedVF(RHI::VertexFormat f) {
    using S = Shading::SerializedVertexFormat;
    switch (f) {
        case RHI::VertexFormat::Float32:     return S::Float32;
        case RHI::VertexFormat::Float32x2:   return S::Float32x2;
        case RHI::VertexFormat::Float32x3:   return S::Float32x3;
        case RHI::VertexFormat::Float32x4:   return S::Float32x4;
        case RHI::VertexFormat::UInt8x4Norm: return S::UInt8x4Norm;
        case RHI::VertexFormat::Int16x2Norm: return S::Int16x2Norm;
    }
    return S::Float32;
}

void WriteVertexLayout(BinWriter& w, const RHI::VertexLayout& vl) {
    w.U32(vl.stride);
    w.U32((uint32_t)vl.attributes.size());
    for (const auto& a : vl.attributes) {
        w.U32(a.location);
        w.U8((uint8_t)ToSerializedVF(a.format));
        w.U32(a.offset);
    }
}

// Имена + slot'ы текстур-самплеров в порядке Texture2D-properties.
// Slot = index = номер регистра t/s в HLSL (GL: текстурный юнит; D3D12: слот
// таблицы SRV/сэмплеров) - см. AssignSamplerBindings в SpirvTranspiler.
void WriteSamplerBindings(BinWriter& w, const ShaderAsset& asset, bool lit) {
    std::vector<std::string> texNames;
    for (const auto& p : asset.properties) {
        if (p.type == PropertyType::Texture2D) texNames.push_back(p.name);
    }
    // Освещаемый pass: карта теней движка - следующий регистр (ShadowMapSlot).
    if (lit) texNames.push_back(kShadowMapName);
    w.U32((uint32_t)texNames.size());
    for (uint32_t i = 0; i < texNames.size(); ++i) {
        w.Str(texNames[i]);
        w.U32(i);         // unit = регистр tN / sN
    }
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
PackPassVariants(BinWriter& w, const ShaderAsset& asset, const ShaderPass& pass,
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

    WriteUboReflection(w, *reflect);
    WriteSamplerBindings(w, asset, NeedsShadowMap(preprocessed->source));
    WriteVertexLayout(w, *vertexLayout);

    // ---- Keywords list (bit ↔ name mapping) ----
    const auto keywords = CollectKeywords(pass);
    if (keywords.size() > 63) {
        return std::unexpected(PackError{
            "too many keywords (" + std::to_string(keywords.size()) +
            "), max 63 - keyword mask is u64"
        });
    }
    w.U32((uint32_t)keywords.size());
    for (const auto& k : keywords) w.Str(k);

    // ---- Variants: 2^N комбинаций ----
    const uint64_t variantCount = (uint64_t)1 << keywords.size();
    w.U32((uint32_t)variantCount);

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
        struct TargetBlob {
            Shading::ShaderBinaryTarget target;
            std::vector<uint8_t>         vertex;
            std::vector<uint8_t>         fragment;
        };
        std::vector<TargetBlob> blobs;

        auto addText = [&](Shading::ShaderBinaryTarget t,
                           const std::string& vs, const std::string& fs) {
            TargetBlob b;
            b.target = t;
            b.vertex.assign(vs.begin(), vs.end());
            b.fragment.assign(fs.begin(), fs.end());
            blobs.push_back(std::move(b));
        };

        if (auto vs = TranspileSpirvToGlslES300(*vsSpv), fs = TranspileSpirvToGlslES300(*fsSpv);
            vs && fs) {
            addText(Shading::ShaderBinaryTarget::GLSL_ES_300, *vs, *fs);
        }
        if (auto vs = TranspileSpirvToMsl(*vsSpv), fs = TranspileSpirvToMsl(*fsSpv);
            vs && fs) {
            addText(Shading::ShaderBinaryTarget::MSL, *vs, *fs);
        }
        if (auto vs = TranspileSpirvToHlsl(*vsSpv), fs = TranspileSpirvToHlsl(*fsSpv);
            vs && fs) {
            addText(Shading::ShaderBinaryTarget::HLSL, *vs, *fs);
        }
        // Vulkan: raw SPIR-V байты.
        {
            TargetBlob b;
            b.target   = Shading::ShaderBinaryTarget::SPIRV;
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
            TargetBlob b;
            b.target   = Shading::ShaderBinaryTarget::DXIL;
            b.vertex   = std::move(*vs);
            b.fragment = std::move(*fs);
            blobs.push_back(std::move(b));
        }

        if (blobs.empty()) {
            return std::unexpected(PackError{
                "variant 0x" + std::to_string(mask) + ": no targets emitted" });
        }

        // -------- Запись --------
        w.U64(mask);
        w.U32((uint32_t)blobs.size());
        for (const auto& b : blobs) {
            w.U8((uint8_t)b.target);
            w.U32((uint32_t)b.vertex.size());   w.Bytes(b.vertex.data(),   b.vertex.size());
            w.U32((uint32_t)b.fragment.size()); w.Bytes(b.fragment.data(), b.fragment.size());
        }
    }

    return {};
}

} // namespace

// =========================================================================
// Entry
// =========================================================================

std::expected<std::vector<uint8_t>, PackError>
PackShaderBinary(const ShaderAsset& asset) {
    BinWriter w;
    PackContext packCtx;

    // Header
    w.Bytes(Shading::kShaderBinaryMagic, 8);
    w.U32(Shading::kShaderBinaryVersion);

    w.Str(asset.name);

    // Properties
    w.U32((uint32_t)asset.properties.size());
    for (const auto& p : asset.properties) WriteProperty(w, p);

    // SubShaders
    w.U32((uint32_t)asset.subShaders.size());
    for (const auto& ss : asset.subShaders) {
        // tags
        w.U32((uint32_t)ss.tags.size());
        for (const auto& [k, v] : ss.tags) { w.Str(k); w.Str(v); }
        // passes
        w.U32((uint32_t)ss.passes.size());
        for (const auto& p : ss.passes) {
            w.Str(p.name);
            auto rsOk = WriteRenderState(w, p.state);
            if (!rsOk) return std::unexpected(rsOk.error());
            auto packOk = PackPassVariants(w, asset, p, packCtx);
            if (!packOk) return std::unexpected(packOk.error());
        }
    }

    // Fallback
    w.Str(asset.fallback.value_or(std::string{}));

    // ---- Hot-reload metadata (v7) ----
    // Абсолютный путь к source .shader на build-машине + список .hlsli deps.
    // Runtime watch'ит эти файлы; на target machine они могут не существовать,
    // тогда hot-reload silently no-op.
    w.Str(asset.sourcePath);
    w.U32((uint32_t)packCtx.hotReloadDeps.size());
    for (const auto& dep : packCtx.hotReloadDeps) w.Str(dep);

    return std::move(w.out);
}

} // namespace Fire2D::Shaderc
