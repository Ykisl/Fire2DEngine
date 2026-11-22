// IO::ReadShaderData (.fgs reflection) против ВСТРОЕННЫХ blob'ов движка -
// реальные фикстуры, без hand-assembly; запись прочитанного = те же байты (тул
// пишет через IO::WriteShaderData); битые файлы. + StandardVertexLayout reflection.
#include "TestHarness.h"
#include "Suites.h"
#include <Fire2D/IO/Shader/ShaderSerialization.h>
#include <Fire2D/Graphics/VertexLayout.h>
#include <Fire2D/Graphics/Vertex.h>
#include <Fire2D/RHI/BlendState.h>
#include <cstdint>
#include <optional>
#include <vector>

namespace Fire2D::Shading {
    extern const std::uint8_t kShader_Sprite[]; extern const std::size_t kShader_Sprite_Size;
    extern const std::uint8_t kShader_Line[];   extern const std::size_t kShader_Line_Size;
    extern const std::uint8_t kShader_LinearPresent[]; extern const std::size_t kShader_LinearPresent_Size;
    extern const std::uint8_t kShader_MaskResolve[];   extern const std::size_t kShader_MaskResolve_Size;
    extern const std::uint8_t kShader_BlendOpTest[];   extern const std::size_t kShader_BlendOpTest_Size;
}

using namespace Fire2D;

namespace {

std::optional<IO::ShaderData> ParseShaderBinary(const std::uint8_t* data, std::size_t size) {
    IO::ShaderData out;
    if (!IO::ReadShaderData(data, size, out)) return std::nullopt;
    return out;
}

// Чтение -> запись даёт ровно встроенные байты.
bool RoundTrips(const std::uint8_t* data, std::size_t size) {
    auto d = ParseShaderBinary(data, size);
    return d && IO::WriteShaderData(*d) == std::vector<std::uint8_t>(data, data + size);
}

} // namespace

void RunShaderBinaryTests() {
    Test::Suite s("ShaderBinary");

    // StandardVertexLayout reflection. Единый Vertex = Vec3 pos + Vec2 uv +
    // Color = 36 байт (после унификации Vertex2D/Vertex3D -> Vertex).
    CHECK(Graphics::StandardVertexLayout().stride == sizeof(Graphics::Vertex));
    CHECK(sizeof(Graphics::Vertex) == 36);

    // ---------- Sprite built-in ----------
    auto sprite = ParseShaderBinary(Shading::kShader_Sprite, Shading::kShader_Sprite_Size);
    CHECK(sprite.has_value());
    if (sprite) {
        CHECK(sprite->name == "Sprite");
        CHECK(!sprite->subShaders.empty());
        CHECK(!sprite->subShaders[0].passes.empty());
        const auto& pass = sprite->subShaders[0].passes[0];
        CHECK(pass.vertexLayout.stride == 36);   // matches Vertex (Vec3 pos + Vec2 uv + Vec4 color)
        bool hasMainTex = false;
        for (const auto& sb : pass.samplers) if (sb.name == "_MainTex") hasMainTex = true;
        CHECK(hasMainTex);
        bool hasAlpha = false;
        for (const auto& k : pass.keywords) if (k == "ALPHA_TEST") hasAlpha = true;
        CHECK(hasAlpha);
        bool hasTint = false;
        for (const auto& p : sprite->properties) if (p.name == "_Tint") hasTint = true;
        CHECK(hasTint);
    }

    // ---------- Line built-in ----------
    auto line = ParseShaderBinary(Shading::kShader_Line, Shading::kShader_Line_Size);
    CHECK(line.has_value());
    if (line) CHECK(line->name == "Line");

    // ---------- мигрированные fullscreen built-ins (v11: float2 -> float3 a_Pos) ----------
    // Эти два шейдера сменили stride 32->36 в Vertex-унификации. Пиннинг reflected
    // stride защищает от регрессии обратно в float2 (которую ни сборка, ни RenderTests
    // не ловят - Mesh layout-agnostic, mismatch = тихий GPU-мусор). Кормятся
    // Primitives::Quad (Vertex/vec3), поэтому ДОЛЖНЫ быть 36.
    auto present = ParseShaderBinary(Shading::kShader_LinearPresent, Shading::kShader_LinearPresent_Size);
    CHECK(present.has_value());
    if (present && !present->subShaders.empty() && !present->subShaders[0].passes.empty())
        CHECK(present->subShaders[0].passes[0].vertexLayout.stride == 36);

    auto mask = ParseShaderBinary(Shading::kShader_MaskResolve, Shading::kShader_MaskResolve_Size);
    CHECK(mask.has_value());
    if (mask && !mask->subShaders.empty() && !mask->subShaders[0].passes.empty())
        CHECK(mask->subShaders[0].passes[0].vertexLayout.stride == 36);

    // ---------- blend / blendop round-trip (cooked фикстура) ----------
    // BlendOpTest.shader проходит реальный glslang->packager и встраивается.
    // Проверяем что blend factors И blend op'ы (раньше всегда хардкодились Add)
    // доезжают до RHI::RenderState через parser->packager->reader.
    using BF = RHI::BlendFactor;
    using BO = RHI::BlendOp;
    auto bop = ParseShaderBinary(Shading::kShader_BlendOpTest, Shading::kShader_BlendOpTest_Size);
    CHECK(bop.has_value());
    if (bop) {
        CHECK(bop->name == "BlendOpTest");
        CHECK(!bop->subShaders.empty());
        if (!bop->subShaders.empty()) {
            const auto& passes = bop->subShaders[0].passes;
            CHECK(passes.size() == 2);
            if (passes.size() == 2) {
                // Pass 0: blend One One + blendop Min -> op fan-out на color+alpha.
                const auto& b0 = passes[0].state.blend;
                CHECK(b0.enabled);
                CHECK(b0.srcColor == BF::One);
                CHECK(b0.dstColor == BF::One);
                CHECK(b0.srcAlpha == BF::One);
                CHECK(b0.dstAlpha == BF::One);
                CHECK(b0.opColor  == BO::Min);   // раньше было бы Add (хардкод)
                CHECK(b0.opAlpha  == BO::Min);

                // Pass 1: раздельные factors + раздельные op'ы (RevSub, Max).
                const auto& b1 = passes[1].state.blend;
                CHECK(b1.enabled);
                CHECK(b1.srcColor == BF::One);
                CHECK(b1.dstColor == BF::OneMinusSrcAlpha);
                CHECK(b1.srcAlpha == BF::SrcAlpha);
                CHECK(b1.dstAlpha == BF::DstColor);
                CHECK(b1.opColor  == BO::ReverseSubtract);
                CHECK(b1.opAlpha  == BO::Max);
            }
        }
    }

    // ---------- запись = файл тула ----------
    CHECK(RoundTrips(Shading::kShader_Sprite, Shading::kShader_Sprite_Size));
    CHECK(RoundTrips(Shading::kShader_Line, Shading::kShader_Line_Size));
    CHECK(RoundTrips(Shading::kShader_LinearPresent, Shading::kShader_LinearPresent_Size));
    CHECK(RoundTrips(Shading::kShader_MaskResolve, Shading::kShader_MaskResolve_Size));
    CHECK(RoundTrips(Shading::kShader_BlendOpTest, Shading::kShader_BlendOpTest_Size));
    if (bop && bop->subShaders.size() == 1) {
        // Не заданные автором zwrite / ztest остаются пустыми (устройство берёт свои).
        const auto& st = bop->subShaders[0].passes[0].state;
        const RHI::RenderState rs = st.ToRenderState();
        CHECK(rs.depth.testEnabled == st.depthTest.has_value());
        CHECK(rs.blend.enabled && rs.blend.opColor == RHI::BlendOp::Min);
    }

    // ---------- теги pass'а (LightMode) ----------
    if (bop && bop->subShaders.size() == 1 && bop->subShaders[0].passes.size() == 2) {
        CHECK_MSG(bop->subShaders[0].passes[0].tags.empty(), "a pass without tags has none (Forward)");
        IO::ShaderData tagged = *bop;
        tagged.subShaders[0].passes[1].tags = { { "LightMode", "ShadowCaster" }, { "Custom", "x" } };
        const std::vector<std::uint8_t> bytes = IO::WriteShaderData(tagged);
        auto back = ParseShaderBinary(bytes.data(), bytes.size());
        CHECK(back.has_value());
        if (back) {
            const auto& p1 = back->subShaders[0].passes[1];
            CHECK(p1.tags.size() == 2 && p1.FindTag("LightMode") && *p1.FindTag("LightMode") == "ShadowCaster");
            CHECK(p1.FindTag("Custom") && *p1.FindTag("Custom") == "x" && !p1.FindTag("Queue"));
        }
    }

    // ---------- rejection ----------
    const std::uint8_t bad[16] = { 'X','X','X','X','X','X','X','X', 0,0,0,0,0,0,0,0 };
    CHECK(!ParseShaderBinary(bad, 16).has_value());   // bad magic
    CHECK(!ParseShaderBinary(bad, 3).has_value());    // too short for magic
    {
        const std::vector<std::uint8_t> line(Shading::kShader_Line, Shading::kShader_Line + Shading::kShader_Line_Size);
        bool truncatedOk = true;   // любой обрезок - ошибка, не мусор
        for (std::size_t n = 0; n < line.size(); n += 97)
            if (ParseShaderBinary(line.data(), n)) truncatedOk = false;
        CHECK_MSG(truncatedOk, "every truncated .fgs must be rejected");
        std::vector<std::uint8_t> old = line;
        old[8] = 13;                                    // версия 13 (без тегов pass'а)
        IO::ShaderData data;
        std::string    error;
        CHECK(!IO::ReadShaderData(old.data(), old.size(), data, &error) &&
              error.find("re-cook") != std::string::npos);
    }
}
