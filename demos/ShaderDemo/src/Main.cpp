// Демо «.fgs loader + multi-pass».
//
// Грузит две вещи:
//   • Sprite.fgs - внешний файл (single-pass), через Assets::LoadShader
//   • Outline.shader   - встроенный в .exe через fire2d_add_shader (2 pass'а:
//                        контур + основной спрайт)
//
// Управление:
//   SPACE  - переключить multi_compile keyword ALPHA_TEST в Sprite shader.
//   TAB    - переключаться между Sprite и Outline материалами на mesh.

#include <Fire2D/Fire2D.h>
#include <Fire2D/IO/Shader/ShaderSerialization.h>

#include <cmath>
#include <cstdint>
#include <vector>

using namespace Fire2D;
using namespace Fire2D::Math;

// Outline shader, встроенный через Fire2DShaderc --emit-cpp.
namespace Fire2D::Shading {
    extern const std::uint8_t kShader_Outline[];
    extern const std::size_t  kShader_Outline_Size;
}

namespace {

std::shared_ptr<Graphics::Texture> MakeCheckerboard() {
    constexpr int N = 64;
    constexpr int CELL = 8;
    std::vector<uint32_t> pixels(N * N);
    for (int y = 0; y < N; ++y) {
        for (int x = 0; x < N; ++x) {
            const bool cell = (((x / CELL) + (y / CELL)) & 1) != 0;
            pixels[y * N + x] = cell ? 0xFFFFFFFFu : 0x40303040u;
        }
    }
    Graphics::TextureOptions opts;
    opts.minFilter = RHI::TextureFilter::Nearest;
    opts.magFilter = RHI::TextureFilter::Nearest;
    return Graphics::Texture::FromPixels(
        pixels.data(), N, N, RHI::PixelFormat::RGBA8, opts);
}

} // namespace

// ShaderHost - GameObject держит mesh+materials, тикает input/animation. Меш
// рисуется MeshRenderer-компонентом (заменяет legacy OnRender Application'а).
class ShaderHost : public GameObject {
public:
    void OnStart() override {
        m_Camera.SetViewSize(2.0f);
        m_Camera.backgroundColor = { 0.1f, 0.12f, 0.16f, 1.0f };  // фон экрана
        m_Camera.MakeMain();

        auto texture = MakeCheckerboard();

        // ---- Sprite (single-pass) - из внешнего .fgs ----
        if (auto shader = Assets::LoadShader(
                "Sprite.fgs", Graphics::StandardVertexLayout()))
        {
            m_SpriteMaterial = std::make_shared<Graphics::Material>(shader);
            m_SpriteMaterial->SetTexture("_MainTex", texture);
            m_SpriteMaterial->SetFloat("_Cutoff", 0.3f);
            FIRE2D_INFO("Sprite shader: " + std::to_string(shader->PassCount()) + " pass(es)");
        }

        // ---- Outline (multi-pass) - встроенный байт-массив ----
        if (IO::ShaderData data;
            IO::ReadShaderData(Shading::kShader_Outline, Shading::kShader_Outline_Size, data))
        {
            auto shader = Graphics::Shader::Create(data);
            if (shader) {
                m_OutlineMaterial = std::make_shared<Graphics::Material>(shader);
                m_OutlineMaterial->SetTexture("_MainTex", texture);
                FIRE2D_INFO("Outline shader: " + std::to_string(shader->PassCount()) + " pass(es)");
            }
        }

        m_Active = m_OutlineMaterial ? m_OutlineMaterial : m_SpriteMaterial;

        m_Mr = AddComponent<MeshRenderer>();
        m_Mr->mesh = Graphics::Primitives::Quad(
            Rect{ -0.7f, -0.7f, 1.4f, 1.4f },
            { 1.0f, 1.0f, 1.0f, 1.0f });
        m_Mr->material = m_Active;
    }

    void OnUpdate(float) override {
        if (!m_Mr || !m_Mr->mesh || !m_Active) return;

        // TAB - переключение между sprite и outline material'ами.
        if (Input::IsKeyPressed(Input::Key::Tab)) {
            if (m_Active == m_OutlineMaterial && m_SpriteMaterial) {
                m_Active = m_SpriteMaterial;
                FIRE2D_INFO("Material: Sprite (single-pass)");
            } else if (m_OutlineMaterial) {
                m_Active = m_OutlineMaterial;
                FIRE2D_INFO("Material: Outline (multi-pass)");
            }
            m_Mr->material = m_Active;
        }

        // SPACE - toggle ALPHA_TEST keyword в Sprite shader.
        if (Input::IsKeyPressed(Input::Key::Space) && m_SpriteMaterial) {
            const bool on = m_SpriteMaterial->IsKeywordEnabled("ALPHA_TEST");
            if (on) m_SpriteMaterial->DisableKeyword("ALPHA_TEST");
            else    m_SpriteMaterial->EnableKeyword ("ALPHA_TEST");
            FIRE2D_INFO(std::string("Sprite ALPHA_TEST: ") + (on ? "OFF" : "ON"));
        }

        // Анимированный тинт - наглядно что UBO обновляется в каждом фрейме.
        m_Time += 1.0f / 60.0f;
        const float r = 0.5f + 0.5f * std::sin(m_Time * 1.0f);
        const float g = 0.5f + 0.5f * std::sin(m_Time * 1.3f);
        const float b = 0.5f + 0.5f * std::sin(m_Time * 1.7f);
        m_Active->SetVec4("_Tint", { r, g, b, 1.0f });
    }

private:
    Graphics::BaseCamera                m_Camera;
    std::shared_ptr<Graphics::Material> m_SpriteMaterial;
    std::shared_ptr<Graphics::Material> m_OutlineMaterial;
    std::shared_ptr<Graphics::Material> m_Active;
    MeshRenderer*                       m_Mr   = nullptr;
    float                               m_Time = 0.0f;
};

class ShaderDemo : public Application {
public:
    ShaderDemo() : Application(WindowDesc{ "Fire2D - multi-pass shader demo", 1280, 720 }) {}
    void OnInit() override { Instantiate<ShaderHost>(); }
};

int main(int, char**) {
    ShaderDemo demo;
    demo.Run();
    return 0;
}
