// Демо «Textured Quad».
// Процедурная шахматка 64×64 загружается как текстура через Texture::FromPixels
// и отображается на квадрате с помощью Material + стандартного Vertex2D-layout.

#include <Fire2D/Fire2D.h>
#include <cstdint>
#include <vector>

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {

constexpr const char* kVertexSrc = R"(#version 300 es
precision highp float;
layout(location = 0) in vec2 a_Pos;
layout(location = 1) in vec2 a_UV;
layout(location = 2) in vec4 a_Color;
uniform mat4 u_ViewProj;
out vec2 v_UV;
out vec4 v_Color;
void main() {
    v_UV    = a_UV;
    v_Color = a_Color;
    gl_Position = u_ViewProj * vec4(a_Pos, 0.0, 1.0);
}
)";

constexpr const char* kFragmentSrc = R"(#version 300 es
precision mediump float;
in  vec2 v_UV;
in  vec4 v_Color;
uniform sampler2D u_MainTex;
uniform vec4      u_Tint;
out vec4 o_Color;
void main() {
    o_Color = texture(u_MainTex, v_UV) * v_Color * u_Tint;
}
)";

// Генерирует 64×64 RGBA8 шахматку в памяти.
std::shared_ptr<Graphics::Texture> MakeCheckerboard() {
    constexpr int N = 64;
    constexpr int CELL = 8;
    std::vector<uint32_t> pixels(N * N);
    for (int y = 0; y < N; ++y) {
        for (int x = 0; x < N; ++x) {
            const bool cell = (((x / CELL) + (y / CELL)) & 1) != 0;
            pixels[y * N + x] = cell ? 0xFFFFFFFFu   // белый
                                     : 0xFF303040u; // тёмно-синий
        }
    }
    // Nearest-фильтр — чтобы пиксели шахматки оставались чёткими при
    // масштабировании, без блюра.
    Graphics::TextureOptions opts;
    opts.minFilter = RHI::TextureFilter::Nearest;
    opts.magFilter = RHI::TextureFilter::Nearest;
    opts.flipY     = false; // мы генерим пиксели сами, ориентация уже правильная
    return Graphics::Texture::FromPixels(
        pixels.data(), N, N, RHI::PixelFormat::RGBA8, opts);
}

} // namespace

class TexturedQuadDemo : public Application {
public:
    TexturedQuadDemo() : Application(WindowDesc{ "Fire2D — Textured Quad", 1280, 720 }) {}

    void OnInit() override {
        m_Camera.SetViewSize(2.0f);
        m_Camera.MakeMain();

        auto shader = Graphics::Shader::FromSource(
            kVertexSrc, kFragmentSrc,
            Graphics::StandardVertex2DLayout(),
            {}, "textured");

        m_Material = std::make_shared<Graphics::Material>(shader);
        m_Material->SetTexture("u_MainTex", MakeCheckerboard(), /*unit=*/0);
        m_Material->SetVec4  ("u_Tint",     { 1.0f, 1.0f, 1.0f, 1.0f });

        m_Mesh = Graphics::Primitives::Quad(
            Rect{ -0.7f, -0.7f, 1.4f, 1.4f },
            { 1.0f, 1.0f, 1.0f, 1.0f } /* vertex color, умножается на текстуру */);
        m_Mesh->SetMaterial(m_Material);
    }

    void OnRender() override {
        m_Mesh->Draw();
    }

private:
    Graphics::Camera2D                  m_Camera;
    std::shared_ptr<Graphics::Material> m_Material;
    std::unique_ptr<Graphics::Mesh>     m_Mesh;
};

int main(int, char**) {
    TexturedQuadDemo demo;
    demo.Run();
    return 0;
}
