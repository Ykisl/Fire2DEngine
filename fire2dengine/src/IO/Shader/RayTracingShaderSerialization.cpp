// .frt <-> IO::RayTracingShaderData. Только std - файл собирается и в Fire2DShaderc.

#include "Fire2D/IO/Shader/RayTracingShaderSerialization.h"

#include <cstring>

namespace Fire2D::IO {

namespace {

class Writer {
public:
    void U8(uint8_t v)   { m_Out.push_back(v); }
    void U32(uint32_t v) { for (int i = 0; i < 4; ++i) m_Out.push_back(uint8_t(v >> (8 * i))); }
    void Bytes(const void* p, std::size_t n) {
        const auto* b = static_cast<const uint8_t*>(p);
        m_Out.insert(m_Out.end(), b, b + n);
    }
    void Str(const std::string& s) { U32(uint32_t(s.size())); Bytes(s.data(), s.size()); }
    void Strs(const std::vector<std::string>& v) { U32(uint32_t(v.size())); for (const auto& s : v) Str(s); }
    std::vector<uint8_t> Take() { return std::move(m_Out); }

private:
    std::vector<uint8_t> m_Out;
};

class Reader {
public:
    Reader(const uint8_t* data, std::size_t size) : m_P(data), m_End(data + size) {}
    bool U8(uint8_t& v) {
        if (m_End - m_P < 1) return false;
        v = *m_P++;
        return true;
    }
    bool U32(uint32_t& v) {
        if (m_End - m_P < 4) return false;
        v = uint32_t(m_P[0]) | uint32_t(m_P[1]) << 8 | uint32_t(m_P[2]) << 16 | uint32_t(m_P[3]) << 24;
        m_P += 4;
        return true;
    }
    bool Str(std::string& s) {
        uint32_t n = 0;
        if (!U32(n) || std::size_t(m_End - m_P) < n) return false;
        s.assign(reinterpret_cast<const char*>(m_P), n);
        m_P += n;
        return true;
    }
    bool Strs(std::vector<std::string>& v) {
        uint32_t n = 0;
        if (!Count(n)) return false;
        v.resize(n);
        for (auto& s : v) if (!Str(s)) return false;
        return true;
    }
    // Число элементов: каждому нужен хотя бы байт - битый файл не раздует память.
    bool Count(uint32_t& n) { return U32(n) && n <= std::size_t(m_End - m_P); }
    bool Bytes(std::vector<uint8_t>& out) {
        uint32_t n = 0;
        if (!U32(n) || std::size_t(m_End - m_P) < n) return false;
        out.assign(m_P, m_P + n);
        m_P += n;
        return true;
    }
    bool Magic(const char (&magic)[8]) {
        if (m_End - m_P < 8 || std::memcmp(m_P, magic, 8) != 0) return false;
        m_P += 8;
        return true;
    }

private:
    const uint8_t* m_P;
    const uint8_t* m_End;
};

} // namespace

std::vector<uint8_t> WriteRayTracingShaderData(const RayTracingShaderData& a) {
    Writer w;
    w.Bytes(kRayTracingShaderMagic, 8);
    w.U32(kRayTracingShaderVersion);
    w.Str(a.name);
    w.U32(a.maxPayloadSize);
    w.U32(a.maxAttributeSize);
    w.U32(a.maxRecursionDepth);
    w.Strs(a.rayGeneration);
    w.Strs(a.miss);
    w.U32(uint32_t(a.hitGroups.size()));
    for (const auto& h : a.hitGroups) { w.Str(h.name); w.Str(h.closestHit); w.Str(h.anyHit); }
    w.U32(uint32_t(a.bindings.size()));
    for (const auto& b : a.bindings) { w.Str(b.name); w.U8(uint8_t(b.kind)); w.U32(b.slot); w.U32(b.size); }
    w.U32(uint32_t(a.constants.size()));
    for (const auto& c : a.constants) {
        w.Str(c.name);
        w.U32(c.buffer);
        w.U32(c.offset);
        w.U32(c.size);
        w.U8(uint8_t(c.baseType));
        w.U8(c.rows);
        w.U8(c.columns);
        w.U32(c.elements);
        w.U8(c.rowMajor ? 1 : 0);
    }
    w.U32(uint32_t(a.library.size()));
    w.Bytes(a.library.data(), a.library.size());
    w.Str(a.sourcePath);
    w.Strs(a.dependencies);
    return w.Take();
}

bool ReadRayTracingShaderData(const void* data, std::size_t size, RayTracingShaderData& a, std::string* error) {
    auto fail = [&](const char* why) {
        if (error) *error = why;
        return false;
    };
    if (!IsSerializedRayTracingShader(data, size)) return fail("not a cooked ray tracing shader (no F2DRTSHD header)");
    Reader r(static_cast<const uint8_t*>(data), size);
    uint32_t version = 0;
    if (!r.Magic(kRayTracingShaderMagic) || !r.U32(version)) return fail(".frt is truncated");
    if (version != kRayTracingShaderVersion) return fail("unsupported .frt version - re-cook the shader (Fire2DShaderc)");

    a = RayTracingShaderData{};
    uint32_t n = 0;
    if (!r.Str(a.name) || !r.U32(a.maxPayloadSize) || !r.U32(a.maxAttributeSize) || !r.U32(a.maxRecursionDepth) ||
        !r.Strs(a.rayGeneration) || !r.Strs(a.miss) || !r.Count(n))
        return fail(".frt is truncated");
    a.hitGroups.resize(n);
    for (auto& h : a.hitGroups)
        if (!r.Str(h.name) || !r.Str(h.closestHit) || !r.Str(h.anyHit)) return fail(".frt is truncated");

    if (!r.Count(n)) return fail(".frt is truncated");
    a.bindings.resize(n);
    for (auto& b : a.bindings) {
        uint8_t kind = 0;
        if (!r.Str(b.name) || !r.U8(kind) || !r.U32(b.slot) || !r.U32(b.size)) return fail(".frt is truncated");
        if (kind > uint8_t(RayTracingBinding::Kind::Sampler)) return fail("unknown resource kind in .frt");
        b.kind = RayTracingBinding::Kind(kind);
    }

    if (!r.Count(n)) return fail(".frt is truncated");
    a.constants.resize(n);
    for (auto& c : a.constants) {
        uint8_t base = 0, rowMajor = 0;
        if (!r.Str(c.name) || !r.U32(c.buffer) || !r.U32(c.offset) || !r.U32(c.size) || !r.U8(base) ||
            !r.U8(c.rows) || !r.U8(c.columns) || !r.U32(c.elements) || !r.U8(rowMajor))
            return fail(".frt is truncated");
        if (base > uint8_t(RayTracingConstant::BaseType::Bool)) return fail("unknown constant type in .frt");
        c.baseType = RayTracingConstant::BaseType(base);
        c.rowMajor = rowMajor != 0;
    }

    if (!r.Bytes(a.library) || !r.Str(a.sourcePath) || !r.Strs(a.dependencies)) return fail(".frt is truncated");
    return true;
}

} // namespace Fire2D::IO
