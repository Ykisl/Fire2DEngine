// .fgs <-> IO::ShaderData. Только std - файл собирается и в Fire2DShaderc.

#include "Fire2D/IO/Shader/ShaderSerialization.h"
#include "Fire2D/IO/Shader/Layout/SerializedRenderState.h"
#include "Fire2D/IO/Shader/Layout/SerializedVertexFormat.h"

#include <cstring>
#include <optional>

namespace Fire2D::IO {

namespace {

// --- Байты ------------------------------------------------------------------

class Writer {
public:
    void Bytes(const void* p, std::size_t n) {
        const auto* b = static_cast<const uint8_t*>(p);
        m_Out.insert(m_Out.end(), b, b + n);
    }
    void U8(uint8_t v) { m_Out.push_back(v); }
    void U32(uint32_t v) { for (int i = 0; i < 4; ++i) m_Out.push_back(uint8_t(v >> (8 * i))); }
    void U64(uint64_t v) { U32(uint32_t(v)); U32(uint32_t(v >> 32)); }
    void F32(float v) {
        uint32_t bits;
        std::memcpy(&bits, &v, 4);
        U32(bits);
    }
    void Str(const std::string& s) { U32(uint32_t(s.size())); Bytes(s.data(), s.size()); }
    void Blob(const std::vector<uint8_t>& b) { U32(uint32_t(b.size())); Bytes(b.data(), b.size()); }
    std::vector<uint8_t> Take() { return std::move(m_Out); }

private:
    std::vector<uint8_t> m_Out;
};

class Reader {
public:
    Reader(const uint8_t* data, std::size_t size) : m_P(data), m_End(data + size) {}

    bool Failed() const { return m_Failed; }
    std::size_t Remaining() const { return std::size_t(m_End - m_P); }

    uint8_t U8() {
        if (!Ensure(1)) return 0;
        return *m_P++;
    }
    uint32_t U32() {
        if (!Ensure(4)) return 0;
        const uint32_t v = uint32_t(m_P[0]) | uint32_t(m_P[1]) << 8 | uint32_t(m_P[2]) << 16 | uint32_t(m_P[3]) << 24;
        m_P += 4;
        return v;
    }
    uint64_t U64() {
        const uint64_t lo = U32();
        const uint64_t hi = U32();
        return lo | (hi << 32);
    }
    float F32() {
        const uint32_t bits = U32();
        float v;
        std::memcpy(&v, &bits, 4);
        return v;
    }
    std::string Str() {
        const uint32_t n = U32();
        if (!Ensure(n)) return {};
        std::string s(reinterpret_cast<const char*>(m_P), n);
        m_P += n;
        return s;
    }
    void Blob(std::vector<uint8_t>& out) {
        const uint32_t n = U32();
        if (!Ensure(n)) return;
        out.assign(m_P, m_P + n);
        m_P += n;
    }
    // Число элементов: каждому нужен хотя бы байт - битый файл не раздует память.
    uint32_t Count() {
        const uint32_t n = U32();
        if (n > Remaining()) { m_Failed = true; return 0; }
        return n;
    }
    void Fail() { m_Failed = true; }

private:
    bool Ensure(std::size_t n) {
        if (m_Failed || Remaining() < n) { m_Failed = true; return false; }
        return true;
    }

    const uint8_t* m_P;
    const uint8_t* m_End;
    bool           m_Failed = false;
};

// --- Коды фиксированных стадий <-> RHI --------------------------------------

std::optional<RHI::BlendFactor> ToRhi(SerializedBlendFactor f) {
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
    return std::nullopt;
}
SerializedBlendFactor ToSerialized(RHI::BlendFactor f) {
    using S = SerializedBlendFactor;
    using R = RHI::BlendFactor;
    switch (f) {
        case R::Zero:             return S::Zero;
        case R::One:              return S::One;
        case R::SrcAlpha:         return S::SrcAlpha;
        case R::OneMinusSrcAlpha: return S::OneMinusSrcAlpha;
        case R::DstAlpha:         return S::DstAlpha;
        case R::OneMinusDstAlpha: return S::OneMinusDstAlpha;
        case R::SrcColor:         return S::SrcColor;
        case R::OneMinusSrcColor: return S::OneMinusSrcColor;
        case R::DstColor:         return S::DstColor;
        case R::OneMinusDstColor: return S::OneMinusDstColor;
    }
    return S::One;
}

std::optional<RHI::BlendOp> ToRhi(SerializedBlendOp o) {
    using S = SerializedBlendOp;
    using R = RHI::BlendOp;
    switch (o) {
        case S::Add:             return R::Add;
        case S::Subtract:        return R::Subtract;
        case S::ReverseSubtract: return R::ReverseSubtract;
        case S::Min:             return R::Min;
        case S::Max:             return R::Max;
    }
    return std::nullopt;
}
SerializedBlendOp ToSerialized(RHI::BlendOp o) {
    using S = SerializedBlendOp;
    using R = RHI::BlendOp;
    switch (o) {
        case R::Add:             return S::Add;
        case R::Subtract:        return S::Subtract;
        case R::ReverseSubtract: return S::ReverseSubtract;
        case R::Min:             return S::Min;
        case R::Max:             return S::Max;
    }
    return S::Add;
}

std::optional<RHI::CullMode> ToRhi(SerializedCullMode m) {
    switch (m) {
        case SerializedCullMode::Off:   return RHI::CullMode::Off;
        case SerializedCullMode::Front: return RHI::CullMode::Front;
        case SerializedCullMode::Back:  return RHI::CullMode::Back;
    }
    return std::nullopt;
}
SerializedCullMode ToSerialized(RHI::CullMode m) {
    switch (m) {
        case RHI::CullMode::Off:   return SerializedCullMode::Off;
        case RHI::CullMode::Front: return SerializedCullMode::Front;
        case RHI::CullMode::Back:  return SerializedCullMode::Back;
    }
    return SerializedCullMode::Off;
}

std::optional<RHI::CompareOp> ToRhi(SerializedCompareOp c) {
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
    return std::nullopt;
}
SerializedCompareOp ToSerialized(RHI::CompareOp c) {
    using S = SerializedCompareOp;
    using R = RHI::CompareOp;
    switch (c) {
        case R::Never:        return S::Never;
        case R::Less:         return S::Less;
        case R::LessEqual:    return S::LessEqual;
        case R::Equal:        return S::Equal;
        case R::NotEqual:     return S::NotEqual;
        case R::GreaterEqual: return S::GreaterEqual;
        case R::Greater:      return S::Greater;
        case R::Always:       return S::Always;
    }
    return S::Always;
}

std::optional<RHI::StencilOp> ToRhi(SerializedStencilOp o) {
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
    return std::nullopt;
}
SerializedStencilOp ToSerialized(RHI::StencilOp o) {
    using S = SerializedStencilOp;
    using R = RHI::StencilOp;
    switch (o) {
        case R::Keep:           return S::Keep;
        case R::Zero:           return S::Zero;
        case R::Replace:        return S::Replace;
        case R::IncrementClamp: return S::IncrementClamp;
        case R::DecrementClamp: return S::DecrementClamp;
        case R::Invert:         return S::Invert;
        case R::IncrementWrap:  return S::IncrementWrap;
        case R::DecrementWrap:  return S::DecrementWrap;
    }
    return S::Keep;
}

std::optional<RHI::VertexFormat> ToRhi(SerializedVertexFormat f) {
    using S = SerializedVertexFormat;
    using R = RHI::VertexFormat;
    switch (f) {
        case S::Float32:     return R::Float32;
        case S::Float32x2:   return R::Float32x2;
        case S::Float32x3:   return R::Float32x3;
        case S::Float32x4:   return R::Float32x4;
        case S::UInt8x4Norm: return R::UInt8x4Norm;
        case S::Int16x2Norm: return R::Int16x2Norm;
    }
    return std::nullopt;
}
SerializedVertexFormat ToSerialized(RHI::VertexFormat f) {
    using S = SerializedVertexFormat;
    using R = RHI::VertexFormat;
    switch (f) {
        case R::Float32:     return S::Float32;
        case R::Float32x2:   return S::Float32x2;
        case R::Float32x3:   return S::Float32x3;
        case R::Float32x4:   return S::Float32x4;
        case R::UInt8x4Norm: return S::UInt8x4Norm;
        case R::Int16x2Norm: return S::Int16x2Norm;
    }
    return S::Float32;
}

// Код из файла -> значение; неизвестный код - ошибка разбора.
template <typename Code, typename Rhi>
void ReadCode(Reader& r, Rhi& out) {
    const auto v = ToRhi(static_cast<Code>(r.U8()));
    if (v) out = *v;
    else   r.Fail();
}

// --- Запись -----------------------------------------------------------------

void WriteProperty(Writer& w, const ShaderProperty& p) {
    using T = ShaderProperty::Type;
    w.Str(p.name);
    w.Str(p.displayName);
    w.U8(uint8_t(p.type));
    if (p.type == T::Range) {
        w.F32(p.rangeMin);
        w.F32(p.rangeMax);
    }
    switch (p.type) {
        case T::Float:
        case T::Range:
            w.F32(p.defaultValue.fValue);
            break;
        case T::Color:
        case T::Vector:
            w.F32(p.defaultValue.vValue.x); w.F32(p.defaultValue.vValue.y);
            w.F32(p.defaultValue.vValue.z); w.F32(p.defaultValue.vValue.w);
            break;
        case T::Texture2D:
            w.Str(p.defaultValue.sValue);
            w.U8(p.textureOpts ? 1 : 0);
            if (p.textureOpts) {
                w.U8(uint8_t(p.textureOpts->filter));
                w.U8(uint8_t(p.textureOpts->wrap));
                w.U8(p.textureOpts->mipmaps ? 1 : 0);
            }
            break;
    }
}

void WriteRenderState(Writer& w, const ShaderRenderState& s) {
    w.U8(s.blend.enabled ? 1 : 0);
    if (s.blend.enabled) {
        w.U8(uint8_t(ToSerialized(s.blend.srcColor)));
        w.U8(uint8_t(ToSerialized(s.blend.dstColor)));
        w.U8(uint8_t(ToSerialized(s.blend.srcAlpha)));
        w.U8(uint8_t(ToSerialized(s.blend.dstAlpha)));
        w.U8(uint8_t(ToSerialized(s.blend.opColor)));
        w.U8(uint8_t(ToSerialized(s.blend.opAlpha)));
    }
    w.U8(uint8_t(ToSerialized(s.cull)));
    w.U8(s.depthWrite ? 1 : 0);
    if (s.depthWrite) w.U8(*s.depthWrite ? 1 : 0);
    w.U8(s.depthTest ? 1 : 0);
    if (s.depthTest) w.U8(uint8_t(ToSerialized(*s.depthTest)));
    w.U8(s.stencil.enabled ? 1 : 0);
    if (s.stencil.enabled) {
        w.U8(uint8_t(s.stencil.reference));
        w.U8(uint8_t(s.stencil.readMask));
        w.U8(uint8_t(s.stencil.writeMask));
        // Файл хранит одну сторону: front == back (как ShaderLab по умолчанию).
        w.U8(uint8_t(ToSerialized(s.stencil.front.compare)));
        w.U8(uint8_t(ToSerialized(s.stencil.front.passOp)));
        w.U8(uint8_t(ToSerialized(s.stencil.front.failOp)));
        w.U8(uint8_t(ToSerialized(s.stencil.front.depthFailOp)));
    }
}

void WritePass(Writer& w, const ShaderPass& p) {
    w.Str(p.name);
    w.U32(uint32_t(p.tags.size()));
    for (const auto& [k, v] : p.tags) {
        w.Str(k);
        w.Str(v);
    }
    WriteRenderState(w, p.state);
    w.U32(p.materialUboSize);
    w.U32(uint32_t(p.materialFields.size()));
    for (const auto& f : p.materialFields) {
        w.Str(f.name);
        w.U8(uint8_t(f.type));
        w.U32(f.offset);
        w.U32(f.size);
    }
    w.U32(uint32_t(p.samplers.size()));
    for (const auto& s : p.samplers) {
        w.Str(s.name);
        w.U32(s.unit);
    }
    w.U32(p.vertexLayout.stride);
    w.U32(uint32_t(p.vertexLayout.attributes.size()));
    for (const auto& a : p.vertexLayout.attributes) {
        w.U32(a.location);
        w.U8(uint8_t(ToSerialized(a.format)));
        w.U32(a.offset);
    }
    w.U32(uint32_t(p.keywords.size()));
    for (const auto& k : p.keywords) w.Str(k);
    w.U32(uint32_t(p.variants.size()));
    for (const auto& v : p.variants) {
        w.U64(v.keywordMask);
        w.U32(uint32_t(v.blobsPerTarget.size()));
        for (const auto& b : v.blobsPerTarget) {
            w.U8(uint8_t(b.target));
            w.Blob(b.vertex);
            w.Blob(b.fragment);
        }
    }
}

// --- Чтение -----------------------------------------------------------------

void ReadProperty(Reader& r, ShaderProperty& p) {
    using T = ShaderProperty::Type;
    p.name        = r.Str();
    p.displayName = r.Str();
    p.type        = T(r.U8());
    if (p.type == T::Range) {
        p.rangeMin = r.F32();
        p.rangeMax = r.F32();
    }
    switch (p.type) {
        case T::Float:
        case T::Range:
            p.defaultValue.fValue = r.F32();
            break;
        case T::Color:
        case T::Vector:
            p.defaultValue.vValue.x = r.F32(); p.defaultValue.vValue.y = r.F32();
            p.defaultValue.vValue.z = r.F32(); p.defaultValue.vValue.w = r.F32();
            break;
        case T::Texture2D:
            p.defaultValue.sValue = r.Str();
            if (r.U8()) {
                ShaderTextureOptions o;
                o.filter  = ShaderTextureOptions::Filter(r.U8());
                o.wrap    = ShaderTextureOptions::Wrap(r.U8());
                o.mipmaps = r.U8() != 0;
                if (uint8_t(o.filter) > 1 || uint8_t(o.wrap) > 2) r.Fail();
                p.textureOpts = o;
            }
            break;
        default:
            r.Fail();   // неизвестный тип - дальше не разобрать
            break;
    }
}

void ReadRenderState(Reader& r, ShaderRenderState& s) {
    s.blend.enabled = r.U8() != 0;
    if (s.blend.enabled) {
        ReadCode<SerializedBlendFactor>(r, s.blend.srcColor);
        ReadCode<SerializedBlendFactor>(r, s.blend.dstColor);
        ReadCode<SerializedBlendFactor>(r, s.blend.srcAlpha);
        ReadCode<SerializedBlendFactor>(r, s.blend.dstAlpha);
        ReadCode<SerializedBlendOp>(r, s.blend.opColor);
        ReadCode<SerializedBlendOp>(r, s.blend.opAlpha);
    }
    ReadCode<SerializedCullMode>(r, s.cull);
    if (r.U8()) s.depthWrite = r.U8() != 0;
    if (r.U8()) {
        RHI::CompareOp c = RHI::CompareOp::LessEqual;
        ReadCode<SerializedCompareOp>(r, c);
        s.depthTest = c;
    }
    if (r.U8()) {
        s.stencil.enabled   = true;
        s.stencil.reference = r.U8();
        s.stencil.readMask  = r.U8();
        s.stencil.writeMask = r.U8();
        ReadCode<SerializedCompareOp>(r, s.stencil.front.compare);
        ReadCode<SerializedStencilOp>(r, s.stencil.front.passOp);
        ReadCode<SerializedStencilOp>(r, s.stencil.front.failOp);
        ReadCode<SerializedStencilOp>(r, s.stencil.front.depthFailOp);
        s.stencil.back = s.stencil.front;
    }
}

void ReadPass(Reader& r, ShaderPass& p) {
    p.name = r.Str();
    p.tags.resize(r.Count());
    for (auto& [k, v] : p.tags) {
        k = r.Str();
        v = r.Str();
    }
    ReadRenderState(r, p.state);
    p.materialUboSize = r.U32();
    p.materialFields.resize(r.Count());
    for (auto& f : p.materialFields) {
        f.name   = r.Str();
        f.type   = ShaderUboField::Type(r.U8());
        f.offset = r.U32();
        f.size   = r.U32();
        if (uint8_t(f.type) > uint8_t(ShaderUboField::Type::Mat4)) r.Fail();
    }
    p.samplers.resize(r.Count());
    for (auto& s : p.samplers) {
        s.name = r.Str();
        s.unit = r.U32();
    }
    p.vertexLayout.stride = r.U32();
    p.vertexLayout.attributes.resize(r.Count());
    for (auto& a : p.vertexLayout.attributes) {
        a.location = r.U32();
        ReadCode<SerializedVertexFormat>(r, a.format);
        a.offset = r.U32();
    }
    p.keywords.resize(r.Count());
    for (auto& k : p.keywords) k = r.Str();
    p.variants.resize(r.Count());
    for (auto& v : p.variants) {
        v.keywordMask = r.U64();
        v.blobsPerTarget.resize(r.Count());
        for (auto& b : v.blobsPerTarget) {
            b.target = ShaderBinaryTarget(r.U8());   // неизвестная цель - рантайм её просто не выберет
            r.Blob(b.vertex);
            r.Blob(b.fragment);
        }
        if (r.Failed()) return;
    }
}

} // namespace

bool ReadShaderData(const void* data, std::size_t size, ShaderData& out, std::string* error) {
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    if (!IsSerializedShader(data, size)) return fail("not a cooked shader (no F2DSHADR header)");
    Reader r(static_cast<const uint8_t*>(data) + 8, size - 8);
    const uint32_t version = r.U32();
    if (version != kShaderBinaryVersion)
        return fail(".fgs version " + std::to_string(version) + " != engine " +
                    std::to_string(kShaderBinaryVersion) + " - re-cook the shaders (Fire2DShaderc): "
                    "the in-tree build regenerates .fgs, downstream .fres bundles need re-packing");

    out = ShaderData{};
    out.name = r.Str();
    out.properties.resize(r.Count());
    for (auto& p : out.properties) {
        ReadProperty(r, p);
        if (r.Failed()) return fail("broken property '" + p.name + "'");
    }
    out.subShaders.resize(r.Count());
    for (auto& ss : out.subShaders) {
        ss.tags.resize(r.Count());
        for (auto& [k, v] : ss.tags) {
            k = r.Str();
            v = r.Str();
        }
        ss.passes.resize(r.Count());
        for (auto& p : ss.passes) {
            ReadPass(r, p);
            if (r.Failed()) return fail("broken pass '" + p.name + "'");
        }
    }
    std::string fallback = r.Str();
    if (!fallback.empty()) out.fallback = std::move(fallback);
    out.sourcePath = r.Str();
    out.hotReloadDeps.resize(r.Count());
    for (auto& d : out.hotReloadDeps) d = r.Str();
    if (r.Failed()) return fail(".fgs is truncated");
    return true;
}

std::vector<uint8_t> WriteShaderData(const ShaderData& data) {
    Writer w;
    w.Bytes(kShaderBinaryMagic, 8);
    w.U32(kShaderBinaryVersion);
    w.Str(data.name);
    w.U32(uint32_t(data.properties.size()));
    for (const auto& p : data.properties) WriteProperty(w, p);
    w.U32(uint32_t(data.subShaders.size()));
    for (const auto& ss : data.subShaders) {
        w.U32(uint32_t(ss.tags.size()));
        for (const auto& [k, v] : ss.tags) {
            w.Str(k);
            w.Str(v);
        }
        w.U32(uint32_t(ss.passes.size()));
        for (const auto& p : ss.passes) WritePass(w, p);
    }
    w.Str(data.fallback.value_or(std::string{}));
    w.Str(data.sourcePath);
    w.U32(uint32_t(data.hotReloadDeps.size()));
    for (const auto& d : data.hotReloadDeps) w.Str(d);
    return w.Take();
}

} // namespace Fire2D::IO
