// Демо проверки sRGB-ТЕКСТУРНОЙ ноги linear-пайплайна (единственная нога, не
// покрытая Sprites-демо, т.к. там белая процедурная текстура).
//
// gradient.ftex запечён с --srgb → флаг SRgb в заголовке. При linear ON
// Texture::Create читает флаг (TextureData::srgb) и создаёт текстуру RGBA8_SRGB
// (GPU линеаризует sRGB→linear на сэмпле); сцена рендерится в sRGB8 RT;
// present-pass кодирует linear→sRGB обратно в backbuffer.
//
// L - toggle linear ON/OFF. Формат текстуры решается ПРИ ЗАГРУЗКЕ (gate в
//     Texture::Create), поэтому на переключении текстура ПЕРЕЗАГРУЖАется
//     (Unload+Load), иначе сравнение было бы нечестным. Статус - в заголовке.
//
// Что смотреть (gradient полон мид-тонов, где sRGB-кривая важнее всего):
//   ВЕРХ (opaque, белый tint): должен выглядеть ОДИНАКОВО ON/OFF - round-trip
//     identity. Подтверждает: sRGB-текстура + present НЕ темнят и не ломают.
//   НИЗ-лево (50% alpha над mid-gray фоном) и НИЗ-право (две перекрывающиеся
//     полупрозрачные копии): под ON блендинг ЛИНЕЙНО-корректный (чище/ярче в
//     мид-тонах), под OFF - в sRGB (мутнее). Разница = норма (ON правильнее).

#include <Fire2D/Fire2D.h>
#include <Fire2D/Graphics/RenderContext.h>

#include <memory>
#include <string>

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {
constexpr const char* kTexUri = "fres://gradient";
}

class SrgbScene;

namespace {
class SrgbRenderer : public Renderer {
public:
    SrgbScene* owner = nullptr;
    std::optional<Math::Bounds> WorldBounds() const override { return std::nullopt; }
    void Render(Graphics::RenderContext& ctx) override;
};
} // namespace

class SrgbScene : public GameObject {
public:
    std::shared_ptr<Graphics::Texture> m_Tex;

    void OnStart() override {
        m_Cam.SetViewSize(6.0f);
        m_Cam.backgroundColor = { 0.5f, 0.5f, 0.5f, 1.0f }; // mid-gray (blend target)
        m_Cam.MakeMain();
        LoadTex();
        auto* r = AddComponent<SrgbRenderer>();
        r->owner = this;
        UpdateTitle();
    }

    void OnUpdate(float) override {
        if (Input::IsKeyPressed(Input::Key::L)) {
            Graphics::ColorPipeline::SetLinearEnabled(
                !Graphics::ColorPipeline::LinearEnabled());
            LoadTex();        // формат текстуры решается при загрузке → reload
            UpdateTitle();
        }
    }

private:
    void LoadTex() {
        // Unload сбрасывает weak-cache, чтобы повторный Load пере-оценил
        // sRGB-gate под текущее состояние toggle.
        Assets::Current()->Unload(kTexUri);
        m_Tex = Assets::LoadTexture(kTexUri);
    }

    void UpdateTitle() {
        const bool on = Graphics::ColorPipeline::LinearEnabled();
        if (auto* app = GetScene() ? GetScene()->GetApplication() : nullptr) {
            app->GetWindowGraphicsOutput()->SetTitle(
                on ? "Fire2D - sRGB texture demo   [ Linear: ON ]   (press L to toggle)"
                   : "Fire2D - sRGB texture demo   [ Linear: OFF ]  (press L to toggle)");
        }
        FIRE2D_INFO(std::string("Linear pipeline: ") + (on ? "ON" : "OFF") +
                    " (texture reloaded: " +
                    (m_Tex ? (on ? "RGBA8_SRGB" : "RGBA8") : "FAILED") + ")");
    }

    Graphics::BaseCamera m_Cam;
};

namespace {
void SrgbRenderer::Render(Graphics::RenderContext& ctx) {
    if (!owner || !owner->m_Tex) return;
    auto& batch = ctx.Sprites();
    auto draw = [&](Vec2 pos, Vec2 size, Color col) {
        Graphics::Sprite s;
        s.texture  = owner->m_Tex;
        s.position = Vec3{ pos };
        s.size     = size;
        s.color    = col;
        batch.Draw(s);
    };
    // ВЕРХ: opaque reference - идентичен ON/OFF (round-trip identity).
    draw({ 0.0f, 1.8f }, { 4.0f, 2.0f }, Color::White());
    // НИЗ-лево: 50% alpha над mid-gray фоном - blend differs ON/OFF.
    draw({ -2.4f, -1.6f }, { 3.0f, 3.0f }, Color::White().WithAlpha(0.5f));
    // НИЗ-право: две перекрывающиеся полупрозрачные копии - overlap blend.
    draw({ 1.6f, -1.6f }, { 3.0f, 3.0f }, Color{ 1.0f, 1.0f, 1.0f, 0.5f });
    draw({ 2.8f, -1.6f }, { 3.0f, 3.0f }, Color{ 1.0f, 1.0f, 1.0f, 0.5f });
}
} // namespace

class SrgbDemo : public Application {
public:
    SrgbDemo() : Application(WindowDesc{ "Fire2D - sRGB texture demo", 1280, 720 }) {}

    void OnInit() override {
        Assets::MountFres("SrgbDemo.fres");
        Graphics::ColorPipeline::SetLinearEnabled(true);  // стартуем в linear ON
        Instantiate<SrgbScene>();
    }
};

int main(int, char**) {
    SrgbDemo demo;
    demo.Run();
    return 0;
}
