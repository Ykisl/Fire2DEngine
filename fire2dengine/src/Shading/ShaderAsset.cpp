// Десериализация .fgs → ShaderAsset.
//
// Зеркало BinWriter из tools/Fire2DShaderc/src/BinaryPackager.cpp:
// читаем последовательно, валидируя длины. На любую ошибку возвращаем
// nullopt, ошибка идёт в FIRE2D_ERROR.

#include "Fire2D/Shading/ShaderAsset.h"
#include "Fire2D/Core/Log.h"

#include <cstring>
#include <fstream>
#include <sstream>

namespace Fire2D::Shading {

namespace {

// -------------------------------------------------------------------------
// Byte reader - последовательное чтение LE с границ-чеком.
// -------------------------------------------------------------------------

struct BinReader {
    const uint8_t* p = nullptr;
    size_t         remaining = 0;
    bool           failed = false;

    bool Ensure(size_t n) {
        if (remaining < n) { failed = true; return false; }
        return true;
    }
    void Skip(size_t n) {
        if (!Ensure(n)) return;
        p += n; remaining -= n;
    }
    uint8_t U8() {
        if (!Ensure(1)) return 0;
        uint8_t v = *p; ++p; --remaining; return v;
    }
    uint32_t U32() {
        if (!Ensure(4)) return 0;
        uint32_t v = (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
                     ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
        p += 4; remaining -= 4; return v;
    }
    uint64_t U64() {
        uint64_t lo = U32();
        uint64_t hi = U32();
        return lo | (hi << 32);
    }
    float F32() {
        uint32_t bits = U32();
        float v;
        std::memcpy(&v, &bits, 4);
        return v;
    }
    std::string Str() {
        uint32_t n = U32();
        if (!Ensure(n)) return {};
        std::string s((const char*)p, n);
        p += n; remaining -= n;
        return s;
    }
    void Bytes(std::vector<uint8_t>& out, size_t n) {
        if (!Ensure(n)) return;
        out.assign(p, p + n);
        p += n; remaining -= n;
    }
};

// -------------------------------------------------------------------------
// Мэппинг enum'ов формата → RHI::* enum'ы. Симметричны WriteRenderState.
// -------------------------------------------------------------------------

RHI::BlendFactor ToRhi(SerializedBlendFactor f) {
    using S = SerializedBlendFactor;
    using R = RHI::BlendFactor;
    switch (f) {
        case S::Zero:             return R::Zero;
        case S::One:              return R::One;
        case S::SrcAlpha:         return R::SrcAlpha;
        case S::OneMinusSrcAlpha: return R::OneMinusSrcAlpha;
        case S::DstAlpha:         return R::DstAlpha;
        case S::OneMinusDstAlpha: return R::OneMinusDstAlpha;
        case S::SrcColor:         return R::SrcColor;
        case S::OneMinusSrcColor: return R::OneMinusSrcColor;
        case S::DstColor:         return R::DstColor;
        case S::OneMinusDstColor: return R::OneMinusDstColor;
    }
    return R::One;
}
RHI::BlendOp ToRhi(SerializedBlendOp o) {
    switch (o) {
        case SerializedBlendOp::Add:             return RHI::BlendOp::Add;
        case SerializedBlendOp::Subtract:        return RHI::BlendOp::Subtract;
        case SerializedBlendOp::ReverseSubtract: return RHI::BlendOp::ReverseSubtract;
        case SerializedBlendOp::Min:             return RHI::BlendOp::Min;
        case SerializedBlendOp::Max:             return RHI::BlendOp::Max;
    }
    return RHI::BlendOp::Add;
}
RHI::CullMode ToRhi(SerializedCullMode m) {
    switch (m) {
        case SerializedCullMode::Off:   return RHI::CullMode::Off;
        case SerializedCullMode::Front: return RHI::CullMode::Front;
        case SerializedCullMode::Back:  return RHI::CullMode::Back;
    }
    return RHI::CullMode::Off;
}
RHI::CompareOp ToRhi(SerializedCompareOp c) {
    using S = SerializedCompareOp;
    using R = RHI::CompareOp;
    switch (c) {
        case S::Never:        return R::Never;
        case S::Less:         return R::Less;
        case S::LessEqual:    return R::LessEqual;
        case S::Equal:        return R::Equal;
        case S::NotEqual:     return R::NotEqual;
        case S::GreaterEqual: return R::GreaterEqual;
        case S::Greater:      return R::Greater;
        case S::Always:       return R::Always;
    }
    return R::LessEqual;
}

RHI::StencilOp ToRhi(SerializedStencilOp o) {
    using S = SerializedStencilOp;
    using R = RHI::StencilOp;
    switch (o) {
        case S::Keep:           return R::Keep;
        case S::Zero:           return R::Zero;
        case S::Replace:        return R::Replace;
        case S::IncrementClamp: return R::IncrementClamp;
        case S::DecrementClamp: return R::DecrementClamp;
        case S::Invert:         return R::Invert;
        case S::IncrementWrap:  return R::IncrementWrap;
        case S::DecrementWrap:  return R::DecrementWrap;
    }
    return R::Keep;
}

// -------------------------------------------------------------------------
// Чтение составных секций.
// -------------------------------------------------------------------------

bool ReadProperty(BinReader& r, ShaderProperty& p) {
    p.name        = r.Str();
    p.displayName = r.Str();
    p.type        = (SerializedPropertyType)r.U8();
    if (p.type == SerializedPropertyType::Range) {
        p.rangeMin = r.F32();
        p.rangeMax = r.F32();
    }
    switch (p.type) {
        case SerializedPropertyType::Float:
        case SerializedPropertyType::Range:
            p.defaultValue.fValue = r.F32();
            break;
        case SerializedPropertyType::Color:
        case SerializedPropertyType::Vector:
            p.defaultValue.vValue.x = r.F32();
            p.defaultValue.vValue.y = r.F32();
            p.defaultValue.vValue.z = r.F32();
            p.defaultValue.vValue.w = r.F32();
            break;
        case SerializedPropertyType::Texture2D:
            p.defaultValue.sValue = r.Str();
            if (r.U8()) {
                TextureLoadOptions o;
                o.filter  = (SerializedTextureFilter)r.U8();
                o.wrap    = (SerializedTextureWrap)r.U8();
                o.mipmaps = (r.U8() != 0);
                p.textureOpts = o;
            }
            break;
    }
    return !r.failed;
}

bool ReadRenderState(BinReader& r, RHI::RenderState& state) {
    // ---- blend ----
    state.blend.enabled = (r.U8() != 0);
    if (state.blend.enabled) {
        state.blend.srcColor = ToRhi((SerializedBlendFactor)r.U8());
        state.blend.dstColor = ToRhi((SerializedBlendFactor)r.U8());
        state.blend.srcAlpha = ToRhi((SerializedBlendFactor)r.U8());
        state.blend.dstAlpha = ToRhi((SerializedBlendFactor)r.U8());
        state.blend.opColor  = ToRhi((SerializedBlendOp)r.U8());
        state.blend.opAlpha  = ToRhi((SerializedBlendOp)r.U8());
    }
    // ---- cull ----
    state.cull.mode = ToRhi((SerializedCullMode)r.U8());

    // ---- depth ----
    if (r.U8()) state.depth.writeEnabled = (r.U8() != 0);
    if (r.U8()) {
        state.depth.testEnabled = true;
        state.depth.compare = ToRhi((SerializedCompareOp)r.U8());
    }
    // ---- stencil ----
    if (r.U8()) {
        state.stencil.enabled   = true;
        state.stencil.reference = r.U8();
        state.stencil.readMask  = r.U8();
        state.stencil.writeMask = r.U8();

        const auto cmp  = ToRhi((SerializedCompareOp)r.U8());
        const auto pop  = ToRhi((SerializedStencilOp)r.U8());
        const auto fop  = ToRhi((SerializedStencilOp)r.U8());
        const auto zfop = ToRhi((SerializedStencilOp)r.U8());

        // MVP: front == back. ShaderLab по умолчанию задаёт симметричный
        // stencil - если когда-нибудь добавим раздельные front/back в .shader,
        // расширим формат.
        state.stencil.front.compare     = cmp;
        state.stencil.front.passOp      = pop;
        state.stencil.front.failOp      = fop;
        state.stencil.front.depthFailOp = zfop;
        state.stencil.back              = state.stencil.front;
    }

    return !r.failed;
}

bool ReadPass(BinReader& r, ShaderPass& pass) {
    pass.name = r.Str();
    if (!ReadRenderState(r, pass.state)) return false;

    // ---- UBO reflection ----
    pass.materialUboSize = r.U32();
    uint32_t fieldCount = r.U32();
    pass.materialFields.resize(fieldCount);
    for (uint32_t i = 0; i < fieldCount; ++i) {
        UboField& f = pass.materialFields[i];
        f.name   = r.Str();
        f.type   = (SerializedUboFieldType)r.U8();
        f.offset = r.U32();
        f.size   = r.U32();
    }

    // ---- Samplers ----
    uint32_t samplerCount = r.U32();
    pass.samplers.resize(samplerCount);
    for (uint32_t i = 0; i < samplerCount; ++i) {
        pass.samplers[i].name = r.Str();
        pass.samplers[i].unit = r.U32();
    }

    // ---- Vertex layout (v6) ----
    pass.vertexLayout.stride = r.U32();
    uint32_t attrCount = r.U32();
    pass.vertexLayout.attributes.resize(attrCount);
    for (uint32_t i = 0; i < attrCount; ++i) {
        auto& a = pass.vertexLayout.attributes[i];
        a.location = r.U32();
        const auto sf = (SerializedVertexFormat)r.U8();
        switch (sf) {
            case SerializedVertexFormat::Float32:     a.format = RHI::VertexFormat::Float32;     break;
            case SerializedVertexFormat::Float32x2:   a.format = RHI::VertexFormat::Float32x2;   break;
            case SerializedVertexFormat::Float32x3:   a.format = RHI::VertexFormat::Float32x3;   break;
            case SerializedVertexFormat::Float32x4:   a.format = RHI::VertexFormat::Float32x4;   break;
            case SerializedVertexFormat::UInt8x4Norm: a.format = RHI::VertexFormat::UInt8x4Norm; break;
            case SerializedVertexFormat::Int16x2Norm: a.format = RHI::VertexFormat::Int16x2Norm; break;
        }
        a.offset = r.U32();
    }

    // ---- Keywords (v2) ----
    uint32_t keywordCount = r.U32();
    pass.keywords.resize(keywordCount);
    for (uint32_t i = 0; i < keywordCount; ++i) {
        pass.keywords[i] = r.Str();
    }

    // ---- Variants ----
    uint32_t variantCount = r.U32();
    pass.variants.resize(variantCount);
    for (uint32_t v = 0; v < variantCount; ++v) {
        ShaderVariant& var = pass.variants[v];
        var.keywordMask = r.U64();
        uint32_t targetCount = r.U32();
        var.blobsPerTarget.resize(targetCount);
        for (uint32_t t = 0; t < targetCount; ++t) {
            CompiledBlobs& b = var.blobsPerTarget[t];
            b.target = (ShaderBinaryTarget)r.U8();
            r.Bytes(b.vertex,   r.U32());
            r.Bytes(b.fragment, r.U32());
        }
    }
    return !r.failed;
}

} // namespace

std::optional<ShaderAsset> ParseShaderBinary(const uint8_t* data, size_t size) {
    BinReader r{ data, size };

    if (!r.Ensure(8) || std::memcmp(r.p, kShaderBinaryMagic, 8) != 0) {
        FIRE2D_ERROR("ShaderBinary: bad magic");
        return std::nullopt;
    }
    r.Skip(8);

    const uint32_t version = r.U32();
    if (version != kShaderBinaryVersion) {
        FIRE2D_ERROR("ShaderBinary: version mismatch (file=v" + std::to_string(version) +
                     ", engine=v" + std::to_string(kShaderBinaryVersion) +
                     ") - пересобери ассеты (Fire2DShaderc): ABI шейдеров движка изменился. "
                     "In-tree rebuild регенерит .fgs автоматически; downstream .fres-бандлы нужно перекукить.");
        return std::nullopt;
    }

    ShaderAsset asset;
    asset.name = r.Str();

    // ---- Properties ----
    uint32_t propCount = r.U32();
    asset.properties.resize(propCount);
    for (uint32_t i = 0; i < propCount; ++i) {
        if (!ReadProperty(r, asset.properties[i])) {
            FIRE2D_ERROR("ShaderBinary: failed to read property " + std::to_string(i));
            return std::nullopt;
        }
    }

    // ---- SubShaders ----
    uint32_t ssCount = r.U32();
    asset.subShaders.resize(ssCount);
    for (uint32_t i = 0; i < ssCount; ++i) {
        SubShader& ss = asset.subShaders[i];
        uint32_t tagCount = r.U32();
        for (uint32_t t = 0; t < tagCount; ++t) {
            std::string k = r.Str();
            std::string v = r.Str();
            ss.tags.emplace(std::move(k), std::move(v));
        }
        uint32_t passCount = r.U32();
        ss.passes.resize(passCount);
        for (uint32_t p = 0; p < passCount; ++p) {
            if (!ReadPass(r, ss.passes[p])) {
                FIRE2D_ERROR("ShaderBinary: failed to read pass " + std::to_string(p));
                return std::nullopt;
            }
        }
    }

    // ---- Fallback ----
    std::string fb = r.Str();
    if (!fb.empty()) asset.fallback = std::move(fb);

    // ---- Hot-reload metadata (v7) ----
    asset.sourcePath = r.Str();
    uint32_t depCount = r.U32();
    asset.hotReloadDeps.resize(depCount);
    for (uint32_t i = 0; i < depCount; ++i) {
        asset.hotReloadDeps[i] = r.Str();
    }

    if (r.failed) {
        FIRE2D_ERROR("ShaderBinary: unexpected EOF");
        return std::nullopt;
    }
    return asset;
}

std::optional<ShaderAsset> LoadShaderBinaryFile(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) { FIRE2D_ERROR("ShaderBinary: cannot open " + path); return std::nullopt; }
    std::ostringstream ss; ss << f.rdbuf();
    const std::string& s = ss.str();
    return ParseShaderBinary(reinterpret_cast<const uint8_t*>(s.data()), s.size());
}

} // namespace Fire2D::Shading
