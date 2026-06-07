// Демо post-processing'а через RenderTexture.
//
// Сцена (анимированный квадрат) рисуется в off-screen RT, затем fullscreen
// quad с PostFx.shader копирует/трансформирует это в backbuffer.
//
// Управление:
//   W — toggle WAVE keyword       (синусоидальное искажение, u_Time)
//   G — toggle GRAYSCALE keyword  (черно-белый)
//   V — toggle VIGNETTE keyword   (затемнение углов, использует u_Resolution)

#include <Fire2D/Fire2D.h>
#include <Fire2D/Graphics/RenderTexture.h>

#include <cmath>
#include <cstdint>
#include <vector>

using namespace Fire2D;
using namespace Fire2D::Math;

// Sprite shader встроен в Fire2DEngine.lib (MODE EMBED). Берём напрямую,
// чтобы не зависеть от .fres-bundle для built-in шейдеров.
namespace Fire2D::Shading {
    extern const std::uint8_t kShader_Sprite[];
    extern const std::size_t  kShader_Sprite_Size;
}

namespace {

std::shared_ptr<Graphics::Texture> MakeCheckerboard() {
    constexpr int N = 64;
    constexpr int CELL = 8;
    std::vector<uint32_t> pixels(N * N);
    for (int y = 0; y < N; ++y) {
        for (int x = 0; x < N; ++x) {
            const bool cell = (((x / CELL) + (y / CELL)) & 1) != 0;
            pixels[y * N + x] = cell ? 0xFFFF8040u : 0xFF202050u;   // тёплая/холодная клетка
        }
    }
    Graphics::TextureOptions opts;
    opts.minFilter = RHI::TextureFilter::Nearest;
    opts.magFilter = RHI::TextureFilter::Nearest;
    opts.flipY     = false;
    return Graphics::Texture::FromPixels(
        pixels.data(), N, N, RHI::PixelFormat::RGBA8, opts);
}

} // namespace

class PostFxDemo : public Application {
public:
    PostFxDemo() : Application(WindowDesc{ "Fire2D — post-fx via RenderTexture", 1280, 720 }) {}

    void OnInit() override {
        m_SceneCam.SetViewSize(2.0f);
        m_SceneCam.MakeMain();

        // Asset bundle с .fgs шейдером, печётся CMake'ом (PostFxDemo.fres).
        Assets::MountFres("PostFxDemo.fres");

        // Hot-reload: при изменении .shader или .hlsli файлов рядом с этим
        // демо AssetManager автоматически рекомпилирует и перезаливает в GPU.
        // На shipping-машине без shaderc.exe — silently no-op.
        Assets::Current()->EnableShaderHotReload(true);

        // 1. Off-screen render target с 4× MSAA — края шейпов в scene
        // отрисуются сглажено, blit в resolve-texture перед использованием
        // в post-effect.
        Graphics::RenderTextureOptions rtOpts;
        rtOpts.sampleCount = 4;
        m_SceneRT = Graphics::RenderTexture::Create(640, 360, rtOpts);
        if (!m_SceneRT) {
            FIRE2D_ERROR("PostFxDemo: failed to create RenderTexture");
            return;
        }
        FIRE2D_INFO("Scene RT: " + std::to_string(m_SceneRT->Width()) + "x" +
                    std::to_string(m_SceneRT->Height()) + " MSAA=" +
                    std::to_string(m_SceneRT->SampleCount()) + "x");

        // 2. Scene material — built-in Sprite shader из Fire2DEngine.lib.
        if (auto asset = Shading::ParseShaderBinary(
                Shading::kShader_Sprite, Shading::kShader_Sprite_Size))
        {
            auto shader = Graphics::Shader::FromBinary(*asset);
            if (shader) {
                m_SceneMaterial = std::make_shared<Graphics::Material>(shader);
                m_SceneMaterial->SetTexture("_MainTex", MakeCheckerboard());
            }
        }

        m_SceneMesh = Graphics::Primitives::Quad(
            Rect{ -0.8f, -0.8f, 1.6f, 1.6f }, { 1, 1, 1, 1 });
        m_SceneMesh->SetMaterial(m_SceneMaterial);

        // 3. Post-process material — PostFx shader из PostFxDemo.fres.
        // CMake кладёт .fgs в cooked/, fire2d_add_pack пакует в .fres
        // как entry "PostFx" (STRIP_EXT убирает .fgs).
        if (auto shader = Assets::LoadShader("fres://PostFx"))
        {
            m_PostMaterial = std::make_shared<Graphics::Material>(shader);
            m_PostMaterial->SetTexture("_MainTex", m_SceneRT->AsTexture());
            FIRE2D_INFO("PostFx shader loaded ("
                        + std::to_string(shader->PassCount()) + " pass).");
        }

        // Fullscreen quad — покрывает viewport камеры (view size = 2 → [-1..1]).
        m_FullscreenQuad = Graphics::Primitives::Quad(
            Rect{ -1.0f, -1.0f, 2.0f, 2.0f }, { 1, 1, 1, 1 });
        m_FullscreenQuad->SetMaterial(m_PostMaterial);
    }

    void OnRender() override {
        if (!m_SceneRT || !m_SceneMesh || !m_PostMaterial) return;

        if (Input::IsKeyPressed(Input::Key::W)) ToggleKeyword("WAVE");
        if (Input::IsKeyPressed(Input::Key::G)) ToggleKeyword("GRAYSCALE");
        if (Input::IsKeyPressed(Input::Key::V)) ToggleKeyword("VIGNETTE");
        // Время больше не передаём руками — u_Time доступен в любом
        // .fgs шейдере как built-in (заполняется Shader::Bind).

        auto* dev = &Application::GetDevice();

        // ---- Pass 1: рисуем сцену в RT -----------------------------------
        dev->BindRenderTarget(m_SceneRT->Handle());
        dev->SetClearColor({ 0.05f, 0.05f, 0.1f, 1.0f });
        dev->Clear(RHI::ClearFlag_Color);
        m_SceneCam.MakeMain();
        m_SceneMesh->Draw();
        // MSAA → resolve. Для не-MSAA RT — no-op, можно безопасно вызывать.
        m_SceneRT->Resolve();

        // ---- Pass 2: fullscreen-quad с PostFx в backbuffer ---------------
        dev->BindRenderTarget(nullptr);
        RHI::Viewport vp{ 0, 0, (int)GetWindow().Width(), (int)GetWindow().Height() };
        dev->SetViewport(vp);
        m_PostCam.MakeMain();
        m_FullscreenQuad->Draw();

        m_SceneCam.MakeMain();
    }

private:
    void ToggleKeyword(std::string_view name) {
        if (!m_PostMaterial) return;
        const bool on = m_PostMaterial->IsKeywordEnabled(name);
        if (on) m_PostMaterial->DisableKeyword(name);
        else    m_PostMaterial->EnableKeyword (name);
        FIRE2D_INFO(std::string(name) + ": " + (on ? "OFF" : "ON"));
    }

    Graphics::Camera2D                       m_SceneCam;
    Graphics::Camera2D                       m_PostCam;

    std::shared_ptr<Graphics::RenderTexture> m_SceneRT;
    std::shared_ptr<Graphics::Material>      m_SceneMaterial;
    std::shared_ptr<Graphics::Material>      m_PostMaterial;
    std::unique_ptr<Graphics::Mesh>          m_SceneMesh;
    std::unique_ptr<Graphics::Mesh>          m_FullscreenQuad;
};

int main(int, char**) {
    PostFxDemo demo;
    demo.Run();
    return 0;
}
