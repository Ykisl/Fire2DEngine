// Демо «Textured Quad».
// Процедурная шахматка 64×64 загружается как текстура через Texture::FromPixels
// и отображается на квадрате с помощью Material + стандартного Vertex-layout.

#include <Fire2D/Fire2D.h>
#include <Fire2D/IO/Shader/ShaderSerialization.h>
#include <cstdint>
#include <vector>

using namespace Fire2D;
using namespace Fire2D::Math;

namespace Fire2D::Shading {
    // Демо-шейдер встроен в .exe через fire2d_add_shader (--emit-cpp).
    extern const std::uint8_t kShader_TexturedQuad[];
    extern const std::size_t  kShader_TexturedQuad_Size;
}

namespace {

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
    // Nearest-фильтр - чтобы пиксели шахматки оставались чёткими при
    // масштабировании, без блюра.
    // Pixels written top-down (row 0 = top of image) - engine convention.
    Graphics::TextureOptions opts;
    opts.minFilter = RHI::TextureFilter::Nearest;
    opts.magFilter = RHI::TextureFilter::Nearest;
    return Graphics::Texture::FromPixels(
        pixels.data(), N, N, RHI::PixelFormat::RGBA8, opts);
}

} // namespace

// QuadRoot - host GameObject держит камеру + MeshRenderer-компонент.
class QuadRoot : public GameObject {
public:
    void OnStart() override {
        m_Camera.SetViewSize(2.0f);
        m_Camera.backgroundColor = { 0.1f, 0.12f, 0.16f, 1.0f };  // фон экрана
        m_Camera.MakeMain();

        // Авторинг шейдера через .shader (HLSL) → Fire2DShaderc → .fgs blob.
        // Тот же путь, что у движковых built-in'ов: IO::ReadShaderData + Shader::Create.
        IO::ShaderData data;
        auto shader = IO::ReadShaderData(Shading::kShader_TexturedQuad, Shading::kShader_TexturedQuad_Size, data)
                          ? Graphics::Shader::Create(data) : nullptr;

        auto material = std::make_shared<Graphics::Material>(shader);
        material->SetTexture("_MainTex", MakeCheckerboard(), /*unit=*/0);
        material->SetColor  ("_Tint",    Color::White());

        auto* mr = AddComponent<MeshRenderer>();
        mr->mesh = Graphics::Primitives::Quad(
            Rect{ -0.7f, -0.7f, 1.4f, 1.4f },
            { 1.0f, 1.0f, 1.0f, 1.0f } /* vertex color, умножается на текстуру */);
        mr->material = material;
    }

private:
    Graphics::BaseCamera m_Camera;
};

class TexturedQuadDemo : public Application {
public:
    TexturedQuadDemo() : Application(WindowDesc{ "Fire2D - Textured Quad", 1280, 720 }) {}

    void OnInit() override { Instantiate<QuadRoot>(); }
};

int main(int, char**) {
    TexturedQuadDemo demo;
    demo.Run();
    return 0;
}
