// Демо post-processing'а через ДВИЖКОВЫЙ post-process стек (Application::
// AddPostEffect). Раньше демо вручную создавало RT, рендерило в него и блитило
// fullscreen-quad'ом - теперь это делает движок: сцена рисуется как обычно,
// а зарегистрированный MaterialEffect прогоняется между сценой и present'ом.
//
// Управление:
//   W - toggle WAVE keyword       (синусоидальное искажение, u_Time)
//   G - toggle GRAYSCALE keyword  (черно-белый)
//   V - toggle VIGNETTE keyword   (затемнение углов, использует u_Resolution)

#include <Fire2D/Fire2D.h>

#include <cstdint>
#include <string_view>
#include <vector>

using namespace Fire2D;
using namespace Fire2D::Math;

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
    return Graphics::Texture::FromPixels(
        pixels.data(), N, N, RHI::PixelFormat::RGBA8, opts);
}

// Тоглит multi_compile keyword'ы пост-материала по клавишам. Логика в
// GameObject'е (Fire2D-идиома), а не в Application::OnRender.
class FxController : public GameObject {
public:
    explicit FxController(Graphics::MaterialEffect* fx) : m_Fx(fx) {}

    void OnUpdate(float) override {
        if (!m_Fx) return;
        auto* m = m_Fx->material();
        if (!m) return;
        if (Input::IsKeyPressed(Input::Key::W)) Toggle(m, "WAVE");
        if (Input::IsKeyPressed(Input::Key::G)) Toggle(m, "GRAYSCALE");
        if (Input::IsKeyPressed(Input::Key::V)) Toggle(m, "VIGNETTE");
    }

private:
    static void Toggle(Graphics::Material* m, std::string_view k) {
        const bool on = m->IsKeywordEnabled(k);
        if (on) m->DisableKeyword(k);
        else    m->EnableKeyword(k);
        FIRE2D_INFO(std::string(k) + ": " + (on ? "OFF" : "ON"));
    }

    Graphics::MaterialEffect* m_Fx;
};

class PostFxScene : public Scene {
public:
    void OnLoad() override {
        auto* cam = Instantiate<GameObject>()->AddComponent<Camera>(2.0f);
        cam->backgroundColor = { 0.05f, 0.05f, 0.1f, 1.0f };
        cam->MakeMain();

        // Сцена: один спрайт-квад с шахматной текстурой (как было -0.8..0.8).
        auto* go = Instantiate<GameObject>();
        auto* sr = go->AddComponent<SpriteRenderer>();
        sr->texture = MakeCheckerboard();
        sr->size    = { 1.6f, 1.6f };

        // Post-эффект: PostFx.shader из PostFxDemo.fres. Эффекты добавляем в
        // OnLoad (не в Application::OnInit) - там стек уже очищен свопом сцены.
        Graphics::MaterialEffect* fx = nullptr;
        if (auto shader = Assets::LoadShader("fres://PostFx")) {
            auto mat = std::make_shared<Graphics::Material>(shader);
            fx = GetApplication()->AddPostEffect(mat, "postfx");
            FIRE2D_INFO("PostFx effect added (" +
                        std::to_string(shader->PassCount()) + " pass).");
        } else {
            FIRE2D_ERROR("PostFxDemo: failed to load fres://PostFx");
        }

        Instantiate<FxController>(fx);
    }
};

class PostFxDemo : public Application {
public:
    PostFxDemo() : Application(WindowDesc{ "Fire2D - post-fx via PostProcessStack", 1280, 720 }) {}

    void OnInit() override {
        // Bundle с .fgs шейдером, печётся CMake'ом (PostFxDemo.fres).
        Assets::MountFres("PostFxDemo.fres");
        // Hot-reload .shader/.hlsli рядом с демо (на shipping без shaderc - no-op).
        Assets::Current()->EnableShaderHotReload(true);
        LoadScene(std::make_unique<PostFxScene>());
    }
};

} // namespace

int main(int, char**) {
    PostFxDemo demo;
    demo.Run();
    return 0;
}
