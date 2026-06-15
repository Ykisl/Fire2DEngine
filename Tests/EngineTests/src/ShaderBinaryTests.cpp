// ParseShaderBinary (.fgs reflection) против ВСТРОЕННЫХ blob'ов движка -
// реальные фикстуры, без hand-assembly. + StandardVertexLayout reflection.
#include "TestHarness.h"
#include "Suites.h"
#include <Fire2D/Shading/ShaderAsset.h>
#include <Fire2D/Graphics/VertexLayout.h>
#include <Fire2D/Graphics/Vertex.h>
#include <cstdint>

namespace Fire2D::Shading {
    extern const std::uint8_t kShader_Sprite[]; extern const std::size_t kShader_Sprite_Size;
    extern const std::uint8_t kShader_Line[];   extern const std::size_t kShader_Line_Size;
    extern const std::uint8_t kShader_LinearPresent[]; extern const std::size_t kShader_LinearPresent_Size;
    extern const std::uint8_t kShader_MaskResolve[];   extern const std::size_t kShader_MaskResolve_Size;
}

using namespace Fire2D;

void RunShaderBinaryTests() {
    Test::Suite s("ShaderBinary");

    // StandardVertexLayout reflection. Единый Vertex = Vec3 pos + Vec2 uv +
    // Color = 36 байт (после унификации Vertex2D/Vertex3D -> Vertex).
    CHECK(Graphics::StandardVertexLayout().stride == sizeof(Graphics::Vertex));
    CHECK(sizeof(Graphics::Vertex) == 36);

    // ---------- Sprite built-in ----------
    auto sprite = Shading::ParseShaderBinary(Shading::kShader_Sprite, Shading::kShader_Sprite_Size);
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
    auto line = Shading::ParseShaderBinary(Shading::kShader_Line, Shading::kShader_Line_Size);
    CHECK(line.has_value());
    if (line) CHECK(line->name == "Line");

    // ---------- мигрированные fullscreen built-ins (v11: float2 -> float3 a_Pos) ----------
    // Эти два шейдера сменили stride 32->36 в Vertex-унификации. Пиннинг reflected
    // stride защищает от регрессии обратно в float2 (которую ни сборка, ни RenderTests
    // не ловят - Mesh layout-agnostic, mismatch = тихий GPU-мусор). Кормятся
    // Primitives::Quad (Vertex/vec3), поэтому ДОЛЖНЫ быть 36.
    auto present = Shading::ParseShaderBinary(Shading::kShader_LinearPresent, Shading::kShader_LinearPresent_Size);
    CHECK(present.has_value());
    if (present && !present->subShaders.empty() && !present->subShaders[0].passes.empty())
        CHECK(present->subShaders[0].passes[0].vertexLayout.stride == 36);

    auto mask = Shading::ParseShaderBinary(Shading::kShader_MaskResolve, Shading::kShader_MaskResolve_Size);
    CHECK(mask.has_value());
    if (mask && !mask->subShaders.empty() && !mask->subShaders[0].passes.empty())
        CHECK(mask->subShaders[0].passes[0].vertexLayout.stride == 36);

    // ---------- rejection ----------
    const std::uint8_t bad[16] = { 'X','X','X','X','X','X','X','X', 0,0,0,0,0,0,0,0 };
    CHECK(!Shading::ParseShaderBinary(bad, 16).has_value());   // bad magic
    CHECK(!Shading::ParseShaderBinary(bad, 3).has_value());    // too short for magic
}
