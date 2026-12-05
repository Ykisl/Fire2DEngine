// .raytrace -> .frt: прагмы, DXC (lib_6_x), отражение ресурсов, таблица шейдеров.

#include "RayTracingCompiler.h"
#include "DxilCompiler.h"
#include "DxilReflection.h"
#include "HlslPreprocessor.h"
#include "RayTracingInjector.h"

#include <algorithm>
#include <filesystem>
#include <regex>
#include <set>
#include <sstream>

namespace Fire2D::Shaderc {

namespace {

using RayTracingBindingKind = IO::RayTracingBinding::Kind;

// D3D_SHADER_INPUT_TYPE / D3D_SRV_DIMENSION (d3dcommon.h) - числа, чтобы файл
// собирался и без заголовков Windows.
enum InputType : uint32_t {
    kCBuffer = 0, kTexture = 2, kSampler = 3, kUavRwTyped = 4, kStructured = 5, kByteAddress = 7,
    kAccelerationStructure = 12,
};
constexpr uint32_t kDimensionTexture2D = 4;

struct Pragmas {
    uint32_t maxRecursion = 1;
    uint32_t maxPayload   = 0;   // 0 - из шейдеров
    uint32_t maxAttribute = 0;
    std::string target    = "lib_6_3";
    std::vector<std::string> rayGeneration, miss;
    std::vector<IO::RayTracingHitGroup> hitGroups;
    std::vector<std::string> hitGroupLocations;
};

std::string Error(const std::string& where, const std::string& what) { return where + ": error: " + what; }

std::vector<std::string> Split(const std::string& s) {
    std::istringstream in(s);
    std::vector<std::string> out;
    for (std::string t; in >> t;) out.push_back(t);
    return out;
}

bool ParseUInt(const std::string& s, uint32_t& out) {
    if (s.empty() || s.size() > 6 || !std::all_of(s.begin(), s.end(), ::isdigit)) return false;
    out = uint32_t(std::stoul(s));
    return true;
}

// Прагмы с местом в файле (развёрнутый текст несёт #line от препроцессора).
std::expected<Pragmas, RayTracingCompileError> ParsePragmas(const std::string& text, const std::string& path) {
    static const std::regex pragma(R"(^\s*#\s*pragma\s+(\w+)(.*)$)");
    static const std::regex lineDirective(R"(^\s*#\s*line\s+(\d+)(?:\s+\"([^\"]*)\")?)");
    Pragmas p;
    std::string file = path;
    uint32_t    line = 0;
    std::istringstream in(text);
    for (std::string s; std::getline(in, s);) {
        if (!s.empty() && s.back() == '\r') s.pop_back();
        ++line;
        std::smatch m;
        if (std::regex_search(s, m, lineDirective)) {
            line = uint32_t(std::stoul(m[1].str())) - 1;
            if (m[2].matched) file = m[2].str();
            continue;
        }
        if (!std::regex_search(s, m, pragma)) continue;
        const std::string name = m[1].str();
        const std::vector<std::string> args = Split(m[2].str());
        const std::string where = file + ":" + std::to_string(line);
        auto fail = [&](const std::string& what) { return std::unexpected(RayTracingCompileError{ Error(where, what) }); };

        if (name == "max_recursion_depth") {
            if (args.size() != 1 || !ParseUInt(args[0], p.maxRecursion) || p.maxRecursion < 1 || p.maxRecursion > 31)
                return fail("'#pragma max_recursion_depth' expects 1..31");
        } else if (name == "max_payload_size") {
            if (args.size() != 1 || !ParseUInt(args[0], p.maxPayload) || p.maxPayload == 0 || p.maxPayload > 16384)
                return fail("'#pragma max_payload_size' expects bytes, 1..16384");
        } else if (name == "max_attribute_size") {
            if (args.size() != 1 || !ParseUInt(args[0], p.maxAttribute) || p.maxAttribute < 8 || p.maxAttribute > 32)
                return fail("'#pragma max_attribute_size' expects bytes, 8..32");
        } else if (name == "shader_model") {
            static const std::set<std::string> models = { "6.3", "6.4", "6.5", "6.6", "6.7", "6.8" };
            if (args.size() != 1 || !models.count(args[0]))
                return fail("'#pragma shader_model' expects 6.3 .. 6.8");
            p.target = "lib_" + args[0].substr(0, 1) + "_" + args[0].substr(2);
        } else if (name == "raygeneration" || name == "miss") {
            if (args.empty()) return fail("'#pragma " + name + "' expects shader names");
            auto& list = name == "miss" ? p.miss : p.rayGeneration;
            list.insert(list.end(), args.begin(), args.end());
        } else if (name == "hitgroup") {
            if (args.size() < 2) return fail("'#pragma hitgroup' expects: Name closesthit=Func [anyhit=Func]");
            IO::RayTracingHitGroup g;
            g.name = args[0];
            for (std::size_t i = 1; i < args.size(); ++i) {
                const std::size_t eq = args[i].find('=');
                const std::string key = args[i].substr(0, eq), value = eq == std::string::npos ? "" : args[i].substr(eq + 1);
                if (value.empty()) return fail("'#pragma hitgroup': '" + args[i] + "' - expected key=FunctionName");
                if      (key == "closesthit") g.closestHit = value;
                else if (key == "anyhit")     g.anyHit = value;
                else if (key == "intersection")
                    return fail("procedural hit groups (intersection shaders) are not supported yet - triangles only");
                else return fail("'#pragma hitgroup': unknown key '" + key + "' (closesthit / anyhit)");
            }
            p.hitGroups.push_back(std::move(g));
            p.hitGroupLocations.push_back(where);
        }
    }
    return p;
}

// Функции с [shader("kind")] в порядке текста: kind -> имена.
std::vector<std::pair<std::string, std::string>> ShadersInSourceOrder(const std::string& text) {
    static const std::regex attr(R"rx(\[\s*shader\s*\(\s*"(\w+)"\s*\)\s*\]\s*(?:\[[^\]]*\]\s*)*\w+\s+(\w+)\s*\()rx");
    std::vector<std::pair<std::string, std::string>> out;
    for (auto it = std::sregex_iterator(text.begin(), text.end(), attr); it != std::sregex_iterator(); ++it)
        out.emplace_back((*it)[1].str(), (*it)[2].str());
    return out;
}

const char* KindName(DxilShaderKind k) {
    switch (k) {
        case DxilShaderKind::RayGeneration: return "raygeneration";
        case DxilShaderKind::Miss:          return "miss";
        case DxilShaderKind::ClosestHit:    return "closesthit";
        case DxilShaderKind::AnyHit:        return "anyhit";
        case DxilShaderKind::Intersection:  return "intersection";
        case DxilShaderKind::Callable:      return "callable";
        default:                            return "function";
    }
}

const std::set<std::string>& EngineNames() {
    static const std::set<std::string> names = {
        "EngineConstants", "LightConstants", "_RaytracingAccelerationStructure", "_RayTracingInstances",
        "_RayTracingGeometries", "_RayTracingMaterials", "_RayTracingBuffers", "_RayTracingTextures",
        "_RayTracingSampler",
    };
    return names;
}

} // namespace

std::expected<IO::RayTracingShaderData, RayTracingCompileError>
CompileRayTracingShader(const std::string& source, const std::string& path, std::string& warning) {
    auto fail = [&](const std::string& what) {
        return std::unexpected(RayTracingCompileError{ Error(path, what) });
    };
    auto pre = PreprocessHlslIncludes(source, path);
    if (!pre) return fail(pre.error().message);
    auto pragmas = ParsePragmas(pre->source, path);
    if (!pragmas) return std::unexpected(pragmas.error());
    const Pragmas& P = *pragmas;

    IO::RayTracingShaderData asset;
    asset.name              = std::filesystem::path(path).stem().string();
    asset.sourcePath        = path;
    asset.dependencies      = pre->includedFiles;
    asset.maxRecursionDepth = P.maxRecursion;

    const std::string hlsl = BuildRayTracingHlslPrefix(pre->source) + pre->source;
    if (!DxilCompilerAvailable()) {
        warning = path + ": warning: DXC is not available - .frt without a DXIL library (no ray tracing at runtime)";
        return asset;
    }
    auto lib = CompileHlslToDxilLibrary(hlsl, P.target, {}, path);
    if (!lib) return std::unexpected(RayTracingCompileError{ lib.error().message });
    auto info = ReflectDxilLibrary(lib->reflection);
    if (!info) return fail(info.error().message);

    // --- Шейдеры: вид из отражения, порядок - прагмы или текст ---------------
    auto kindOf = [&](const std::string& name) -> std::optional<DxilShaderKind> {
        for (const DxilFunction& f : info->functions) if (f.name == name) return f.kind;
        return std::nullopt;
    };
    std::vector<std::string> sourceRayGen, sourceMiss, sourceClosestHit;
    for (const auto& [kind, name] : ShadersInSourceOrder(pre->source)) {
        if (kind == "raygeneration") sourceRayGen.push_back(name);
        if (kind == "miss")          sourceMiss.push_back(name);
        if (kind == "closesthit")    sourceClosestHit.push_back(name);
    }
    for (const DxilFunction& f : info->functions) {   // объявленные макросами и т.п. - в конец
        auto add = [&](std::vector<std::string>& list) {
            if (std::find(list.begin(), list.end(), f.name) == list.end()) list.push_back(f.name);
        };
        if (f.kind == DxilShaderKind::RayGeneration) add(sourceRayGen);
        if (f.kind == DxilShaderKind::Miss)          add(sourceMiss);
        if (f.kind == DxilShaderKind::ClosestHit)    add(sourceClosestHit);
        if (f.kind == DxilShaderKind::Intersection || f.kind == DxilShaderKind::Callable)
            return fail(std::string(KindName(f.kind)) + " shader '" + f.name + "' - not supported yet "
                        "(triangle geometry: raygeneration / miss / closesthit / anyhit)");
    }
    auto ordered = [&](const std::vector<std::string>& pragma, const std::vector<std::string>& found,
                       DxilShaderKind kind, std::vector<std::string>& out) -> std::optional<std::string> {
        for (const std::string& n : pragma) {
            if (kindOf(n) != kind)
                return "'#pragma " + std::string(KindName(kind)) + "': no [shader(\"" + KindName(kind) + "\")] '" + n + "'";
            out.push_back(n);
        }
        for (const std::string& n : found)
            if (std::find(out.begin(), out.end(), n) == out.end()) out.push_back(n);
        return std::nullopt;
    };
    if (auto e = ordered(P.rayGeneration, sourceRayGen, DxilShaderKind::RayGeneration, asset.rayGeneration)) return fail(*e);
    if (auto e = ordered(P.miss, sourceMiss, DxilShaderKind::Miss, asset.miss)) return fail(*e);
    if (asset.rayGeneration.empty()) return fail("no [shader(\"raygeneration\")] function");

    if (!P.hitGroups.empty()) {
        for (std::size_t i = 0; i < P.hitGroups.size(); ++i) {
            const IO::RayTracingHitGroup& g = P.hitGroups[i];
            auto bad = [&](const std::string& what) {
                return std::unexpected(RayTracingCompileError{ Error(P.hitGroupLocations[i], what) });
            };
            if (kindOf(g.name)) return bad("hit group '" + g.name + "' has the name of a shader function");
            if (!g.closestHit.empty() && kindOf(g.closestHit) != DxilShaderKind::ClosestHit)
                return bad("hit group '" + g.name + "': no [shader(\"closesthit\")] '" + g.closestHit + "'");
            if (!g.anyHit.empty() && kindOf(g.anyHit) != DxilShaderKind::AnyHit)
                return bad("hit group '" + g.name + "': no [shader(\"anyhit\")] '" + g.anyHit + "'");
            if (g.closestHit.empty() && g.anyHit.empty())
                return bad("hit group '" + g.name + "' has no shaders");
        }
        asset.hitGroups = P.hitGroups;
    } else {
        for (const DxilFunction& f : info->functions)
            if (f.kind == DxilShaderKind::AnyHit)
                return fail("anyhit shader '" + f.name + "' is not in a hit group - add "
                            "'#pragma hitgroup Name closesthit=... anyhit=" + f.name + "'");
        for (const std::string& ch : sourceClosestHit) asset.hitGroups.push_back({ ch + "HitGroup", ch, "" });
    }

    // --- Payload / атрибуты (RDAT) ------------------------------------------
    uint32_t payload = 0, attributes = 8;
    const auto sizes = ReadDxilRayTracingSizes(lib->object);
    for (const DxilRayTracingSizes& s : sizes) {
        payload    = std::max(payload, s.payloadSize);
        attributes = std::max(attributes, s.attributeSize);
    }
    if (sizes.empty()) {
        payload = 32;
        warning = path + ": warning: payload size unknown (no RDAT) - using 32 bytes, set '#pragma max_payload_size'";
    }
    if (P.maxPayload) {
        if (P.maxPayload < payload)
            return fail("'#pragma max_payload_size " + std::to_string(P.maxPayload) + "' is smaller than the payload (" +
                        std::to_string(payload) + " bytes)");
        payload = P.maxPayload;
    }
    if (P.maxAttribute) {
        if (P.maxAttribute < attributes)
            return fail("'#pragma max_attribute_size' is smaller than the attributes (" + std::to_string(attributes) + " bytes)");
        attributes = P.maxAttribute;
    }
    asset.maxPayloadSize   = std::max(4u, payload);
    asset.maxAttributeSize = attributes;

    // --- Ресурсы space0 -----------------------------------------------------
    for (const DxilResource& r : info->resources) {
        if (r.space != 0) {
            if (r.space <= 3 && EngineNames().count(r.name)) continue;
            return fail("resource '" + r.name + "' is in space" + std::to_string(r.space) +
                        " - register spaces 1..3 are reserved for the engine (use space0 or no register)");
        }
        if (r.bindCount != 1)
            return fail("resource array '" + r.name + "' - arrays are not supported in space0 yet");
        IO::RayTracingBinding b;
        b.name = r.name;
        b.slot = r.bindPoint;
        uint32_t limit = 0;
        switch (r.type) {
            case kCBuffer:
                b.kind = RayTracingBindingKind::ConstantBuffer;
                limit  = 8;
                for (const DxilConstantBuffer& cb : info->constantBuffers) if (cb.name == r.name) b.size = cb.size;
                break;
            case kTexture:
                if (r.dimension != kDimensionTexture2D)
                    return fail("texture '" + r.name + "' - only Texture2D is supported for now");
                b.kind = RayTracingBindingKind::Texture; limit = 16; break;
            case kStructured: case kByteAddress:
                b.kind = RayTracingBindingKind::Buffer; limit = 16; break;
            case kAccelerationStructure:
                b.kind = RayTracingBindingKind::AccelerationStructure; limit = 16; break;
            case kUavRwTyped:
                if (r.dimension != kDimensionTexture2D)
                    return fail("'" + r.name + "' - only RWTexture2D outputs are supported for now");
                b.kind = RayTracingBindingKind::StorageTexture; limit = 8; break;
            case kSampler:
                b.kind = RayTracingBindingKind::Sampler; limit = 16; break;
            default:
                return fail("resource '" + r.name + "' - this kind is not supported yet "
                            "(cbuffer, Texture2D, StructuredBuffer, ByteAddressBuffer, "
                            "RaytracingAccelerationStructure, RWTexture2D, SamplerState)");
        }
        if (b.slot >= limit)
            return fail("resource '" + r.name + "' uses register " + std::to_string(b.slot) + " - at most " +
                        std::to_string(limit) + " of this kind");
        asset.bindings.push_back(std::move(b));
    }
    std::sort(asset.bindings.begin(), asset.bindings.end(), [](const auto& a, const auto& b) {
        return a.kind != b.kind ? a.kind < b.kind : a.slot < b.slot;
    });

    // --- Поля cbuffer'ов space0 ---------------------------------------------
    for (const IO::RayTracingBinding& b : asset.bindings) {
        if (b.kind != RayTracingBindingKind::ConstantBuffer) continue;
        for (const DxilConstantBuffer& cb : info->constantBuffers) {
            if (cb.name != b.name) continue;
            for (const DxilVariable& v : cb.variables) {
                if (v.baseType == DxilBaseType::Other) continue;
                IO::RayTracingConstant c;
                c.name     = v.name;
                c.buffer   = b.slot;
                c.offset   = v.offset;
                c.size     = v.size;
                c.baseType = IO::RayTracingConstant::BaseType(uint8_t(v.baseType));
                c.rows     = uint8_t(v.rows);
                c.columns  = uint8_t(v.columns);
                c.elements = v.elements;
                c.rowMajor = v.rowMajor;
                asset.constants.push_back(std::move(c));
            }
        }
    }

    asset.library = std::move(lib->object);
    return asset;
}

} // namespace Fire2D::Shaderc
