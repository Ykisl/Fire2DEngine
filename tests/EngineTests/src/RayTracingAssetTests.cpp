// .frt (шейдер трассировки лучей) без GPU: сериализация туда-обратно, битые
// данные, отражение настоящих фикстур Fire2DShaderc (смещения $Globals,
// привязки space0, payload из RDAT), раскладка вершин для GetHitSurface.

#include "TestHarness.h"
#include "Suites.h"

#include <Fire2D/Graphics/RayTracing/RayTracingSceneLayout.h>
#include <Fire2D/Graphics/Vertex.h>
#include <Fire2D/Graphics/VertexLit.h>
#include <Fire2D/IO/Shader/RayTracingShaderSerialization.h>
#include <optional>

#include <algorithm>
#include <cstdint>
#include <cstring>

namespace Fire2D::Shading {
extern const std::uint8_t kRayTracingShader_RtSurface[];
extern const std::size_t  kRayTracingShader_RtSurface_Size;
extern const std::uint8_t kRayTracingShader_RtShadow[];
extern const std::size_t  kRayTracingShader_RtShadow_Size;
}

using namespace Fire2D;
using namespace Fire2D::IO;
using Fire2D::Shading::kRayTracingShader_RtSurface;
using Fire2D::Shading::kRayTracingShader_RtSurface_Size;
using Fire2D::Shading::kRayTracingShader_RtShadow;
using Fire2D::Shading::kRayTracingShader_RtShadow_Size;
using RayTracingBindingKind      = RayTracingBinding::Kind;
using RayTracingConstantBaseType = RayTracingConstant::BaseType;

namespace {

// Чтение в optional - короче проверки.
std::optional<RayTracingShaderData> ParseRayTracingShader(const void* data, std::size_t size) {
    RayTracingShaderData out;
    if (!ReadRayTracingShaderData(data, size, out)) return std::nullopt;
    return out;
}

RayTracingShaderData Sample() {
    RayTracingShaderData a;
    a.name              = "Sample";
    a.maxPayloadSize    = 48;
    a.maxAttributeSize  = 8;
    a.maxRecursionDepth = 3;
    a.rayGeneration     = { "Raygen", "RaygenAO" };
    a.miss              = { "Miss", "ShadowMiss" };
    a.hitGroups         = { { "Opaque", "ClosestHit", "" }, { "Leaves", "ClosestHit", "AlphaTest" } };
    a.bindings          = { { "$Globals", RayTracingBindingKind::ConstantBuffer, 0, 96 },
                            { "_Sky", RayTracingBindingKind::Texture, 1, 0 },
                            { "_Output", RayTracingBindingKind::StorageTexture, 0, 0 } };
    RayTracingConstant c;
    c.name = "_Transform"; c.buffer = 0; c.offset = 32; c.size = 64; c.rows = 4; c.columns = 4; c.rowMajor = true;
    a.constants = { c };
    a.library      = { 'D', 'X', 'B', 'C', 1, 2, 3 };
    a.sourcePath   = "assets/Sample.raytrace";
    a.dependencies = { "assets/Common.hlsli" };
    return a;
}

const RayTracingConstant* Constant(const RayTracingShaderData& a, const char* name) {
    for (const auto& c : a.constants) if (c.name == name) return &c;
    return nullptr;
}

const RayTracingBinding* Binding(const RayTracingShaderData& a, const char* name) {
    for (const auto& b : a.bindings) if (b.name == name) return &b;
    return nullptr;
}

} // namespace

void RunRayTracingAssetTests() {
    Test::Suite s("RayTracingAsset");

    // --- Туда-обратно -------------------------------------------------------
    const RayTracingShaderData a = Sample();
    const std::vector<uint8_t> bin = WriteRayTracingShaderData(a);
    auto b = ParseRayTracingShader(bin.data(), bin.size());
    CHECK(b.has_value());
    if (b) {
        CHECK(b->name == "Sample" && b->maxPayloadSize == 48 && b->maxAttributeSize == 8 && b->maxRecursionDepth == 3);
        CHECK(b->rayGeneration == a.rayGeneration && b->miss == a.miss);
        CHECK(b->hitGroups.size() == 2 && b->hitGroups[1].name == "Leaves" && b->hitGroups[1].anyHit == "AlphaTest" &&
              b->hitGroups[0].anyHit.empty());
        CHECK(b->bindings.size() == 3 && b->bindings[2].kind == RayTracingBindingKind::StorageTexture &&
              b->bindings[1].slot == 1 && b->bindings[0].size == 96);
        CHECK(b->constants.size() == 1 && b->constants[0].offset == 32 && b->constants[0].rowMajor &&
              b->constants[0].rows == 4 && b->constants[0].columns == 4);
        CHECK(b->library == a.library && b->sourcePath == a.sourcePath && b->dependencies == a.dependencies);
        CHECK(WriteRayTracingShaderData(*b) == bin);                   // запись прочитанного - те же байты
    }

    // --- Битые данные: любой обрезок, чужие magic / версия, огромный счётчик -
    bool truncatedOk = true;
    for (std::size_t n = 0; n < bin.size(); ++n)
        if (ParseRayTracingShader(bin.data(), n)) truncatedOk = false;
    CHECK_MSG(truncatedOk, "every truncated .frt must be rejected");
    CHECK(!ParseRayTracingShader(nullptr, 0));
    {
        std::vector<uint8_t> bad = bin;
        bad[0] = 'X';
        CHECK(!ParseRayTracingShader(bad.data(), bad.size()));
        bad = bin;
        bad[8] = uint8_t(kRayTracingShaderVersion + 1);
        CHECK(!ParseRayTracingShader(bad.data(), bad.size()));
        // Счётчик raygen (после magic, версии, имени и трёх u32) - 0xFFFFFFFF.
        bad = bin;
        const std::size_t countAt = 8 + 4 + 4 + a.name.size() + 12;
        std::memset(bad.data() + countAt, 0xFF, 4);
        CHECK(!ParseRayTracingShader(bad.data(), bad.size()));
        // Вид привязки вне перечисления (байт сразу за именем первой привязки).
        bad = bin;
        static constexpr char kGlobals[] = "$Globals";
        const auto name = std::search(bad.begin(), bad.end(), kGlobals, kGlobals + sizeof kGlobals - 1);
        CHECK(name != bad.end());
        if (name != bad.end()) {
            name[sizeof kGlobals - 1] = 42;
            CHECK(!ParseRayTracingShader(bad.data(), bad.size()));
        }
    }

    // --- Настоящие фикстуры (Fire2DShaderc + DXC) ---------------------------
    auto surface = ParseRayTracingShader(kRayTracingShader_RtSurface, kRayTracingShader_RtSurface_Size);
    CHECK(surface.has_value());
    if (surface)   // тул пишет через ту же запись - встроенные байты воспроизводятся
        CHECK(WriteRayTracingShaderData(*surface) ==
              std::vector<uint8_t>(kRayTracingShader_RtSurface, kRayTracingShader_RtSurface + kRayTracingShader_RtSurface_Size));
    if (surface && !surface->library.empty()) {   // без DXC (не Windows) библиотеки нет
        CHECK(surface->name == "RtSurface");
        CHECK(surface->rayGeneration.size() == 1 && surface->rayGeneration[0] == "Raygen");
        CHECK(surface->hitGroups.size() == 1 && surface->hitGroups[0].closestHit == "Hit" &&
              surface->hitGroups[0].name == "HitHitGroup");
        CHECK_MSG(surface->maxPayloadSize == 16, "payload (float4) from RDAT must be 16 bytes");
        CHECK(surface->maxAttributeSize == 8 && surface->maxRecursionDepth == 1);
        const RayTracingBinding* globals = Binding(*surface, "$Globals");
        const RayTracingBinding* output  = Binding(*surface, "_Output");
        CHECK(globals && globals->kind == RayTracingBindingKind::ConstantBuffer && globals->slot == 0 &&
              globals->size == 112);
        CHECK(output && output->kind == RayTracingBindingKind::StorageTexture && output->slot == 0);
        CHECK_MSG(!Binding(*surface, "_RaytracingAccelerationStructure") && !Binding(*surface, "EngineConstants"),
                  "engine resources (space1+) are not shader bindings");
        const RayTracingConstant* mode  = Constant(*surface, "_Mode");
        const RayTracingConstant* bg    = Constant(*surface, "_Background");
        const RayTracingConstant* scale = Constant(*surface, "_Scale");
        const RayTracingConstant* xf    = Constant(*surface, "_Transform");
        CHECK(mode && mode->offset == 0 && mode->baseType == RayTracingConstantBaseType::Int);
        CHECK(bg && bg->offset == 16 && bg->columns == 4 && bg->baseType == RayTracingConstantBaseType::Float);
        CHECK(scale && scale->offset == 32 && scale->size == 4);
        CHECK(xf && xf->offset == 48 && xf->rows == 4 && xf->columns == 4 && !xf->rowMajor && xf->size == 64);
    }
    auto shadow = ParseRayTracingShader(kRayTracingShader_RtShadow, kRayTracingShader_RtShadow_Size);
    CHECK(shadow.has_value());
    if (shadow && !shadow->library.empty()) {
        CHECK(shadow->miss.size() == 2 && shadow->miss[0] == "Miss" && shadow->miss[1] == "ShadowMiss");
        CHECK(shadow->maxRecursionDepth == 2);
        CHECK(shadow->maxPayloadSize == 16);
    }

    // --- Раскладка вершин для GetHitSurface ---------------------------------
    const Graphics::VertexAttributes v = Graphics::VertexAttributesOf<Graphics::Vertex>::Get();
    CHECK(v.stride == 36 && v.position == 0 && v.normal == -1 && v.uv == 12 && v.color == 20);
    const Graphics::VertexAttributes l = Graphics::VertexAttributesOf<Graphics::VertexLit>::Get();
    CHECK(l.stride == 64 && l.position == 0 && l.normal == 12 && l.uv == 24 && l.color == 32);
    struct Custom { float p[3]; float extra; };
    const Graphics::VertexAttributes c = Graphics::VertexAttributesOf<Custom>::Get();
    CHECK(c.stride == 16 && c.position == 0 && c.normal == -1 && c.uv == -1 && c.color == -1);
}
