// DepthDemo - Unity-style depth texture (`_CameraDepthTexture`) в шейдере.
//
// Доказывает: `cam->depthTextureMode = Depth;` заставляет движок снять глубину
// НЕПРОЗРАЧНОЙ сцены (после opaque-прохода) в sampleable depth-текстуру,
// доступную шейдерам по имени `_CameraDepthTexture`. Прозрачный "силовой щит"
// (DepthFade.shader) сэмплит её и подсвечивает кромку там, где приближается к
// геометрии - классический soft-intersection / soft-particle эффект.
//
// Сцена: перспективная камера; ряд НЕПРОЗРАЧНЫХ кубов (MeshRenderer + built-in
// SimpleLit, пишут depth), колеблющихся вдоль Z сквозь плоскость z=0;
// большой полупрозрачный спрайт-поле на z=0 (DepthFade). Когда куб приближается
// к плоскости - вокруг пересечения загорается glow.
//
// Управление:
//   1 - depthTextureMode On/Off (A/B). Off: `_CameraDepthTexture` дефолтит в
//       "far" (white) -> glow исчезает, поле просто плоско-прозрачное.
//   2 - "показать только глубину": debug post-fx визуализирует
//       `_CameraDepthTexture` в grayscale (near светлее, far темнее).

#include <Fire2D/Fire2D.h>
#include <Fire2D/Graphics/Primitives.h>
#include <Fire2D/Graphics/BuiltinShaders.h>

#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {

// Непрозрачный куб, колеблющийся вдоль Z сквозь плоскость поля (z=0). Пишет
// depth (built-in SimpleLit - opaque, ZWrite On) -> попадает в _CameraDepthTexture.
class BobCube : public GameObject {
public:
    BobCube(Color color, float phase, float amp = 1.8f)
        : m_Color(color), m_Phase(phase), m_Amp(amp) {}

    void OnInit() override {
        auto* mr   = AddComponent<MeshRenderer>();
        mr->mesh   = Graphics::Primitives::LitCube(Vec3{ 0.6f, 0.6f, 0.6f });
        // SimpleLit тегован Queue=Geometry -> Material берёт opaque-бакет (2000)
        // из шейдера автоматически (Unity-parity). Кубы пишут depth в Pass1, ДО
        // depth-grab'а -> _CameraDepthTexture их захватывает.
        auto mat = std::make_shared<Graphics::Material>(Graphics::BuiltinShaders::SimpleLit());
        mat->SetColor("_Tint", m_Color);
        mr->material = mat;
    }

    void OnUpdate(float dt) override {
        m_T += dt;
        Vec3 p = transform.position();
        p.z = std::sin(m_T * 0.8f + m_Phase) * m_Amp;   // колебание сквозь z=0
        transform.SetPosition(p);
    }

private:
    Color m_Color;
    float m_Phase;
    float m_Amp;
    float m_T = 0.0f;
};

// Тогл depthTextureMode (A/B): показывает, что glow завязан именно на depth-grab.
class DepthToggle : public GameObject {
public:
    explicit DepthToggle(Camera* cam) : m_Cam(cam) {}
    void OnUpdate(float) override {
        if (!Input::IsKeyPressed(Input::Key::Num1) || !m_Cam) return;
        using DM = Graphics::BaseCamera::DepthTextureMode;
        m_On = !m_On;
        m_Cam->depthTextureMode = m_On ? DM::Depth : DM::None;
        FIRE2D_INFO(std::string("depthTextureMode: ") + (m_On ? "Depth (glow ON)"
                                                              : "None (_CameraDepthTexture=far)"));
    }
private:
    Camera* m_Cam = nullptr;
    bool    m_On  = true;
};

// "Показать только глубину" (key 2): тоглит debug post-fx, который заменяет
// экран grayscale-визуализацией `_CameraDepthTexture` (DepthVisualize.shader).
class DepthViewToggle : public GameObject {
public:
    explicit DepthViewToggle(Graphics::MaterialEffect* fx) : m_Fx(fx) {}
    void OnUpdate(float) override {
        if (!m_Fx || !Input::IsKeyPressed(Input::Key::Num2)) return;
        m_Fx->SetEnabled(!m_Fx->IsEnabled());
        FIRE2D_INFO(std::string("Depth-only view: ") + (m_Fx->IsEnabled() ? "ON" : "OFF"));
    }
private:
    Graphics::MaterialEffect* m_Fx = nullptr;
};

class DepthScene : public Scene {
public:
    void OnLoad() override {
        // Перспективная камера - depth осмыслен. depthTextureMode=Depth включает
        // снятие opaque-depth в _CameraDepthTexture.
        // Умеренный far (30) -> лучше контраст в depth-view (key 2). Смотрит вдоль -Z.
        auto* cam = Camera::CreatePerspective(*this, 55.0f, 0.1f, 30.0f);
        cam->SetPosition({ 0.0f, 0.5f, 9.0f });
        cam->backgroundColor  = { 0.06f, 0.07f, 0.10f, 1.0f };
        cam->depthTextureMode = Graphics::BaseCamera::DepthTextureMode::Depth;

        // Свет кубов: солнце + ambient.
        Light::CreateDirectional(*this, Quat::Euler(-40.0f, -35.0f, 0.0f), Color::White(), 1.1f);
        renderSettings.ambientSkyColor     = Color::Hex(0x6A7A96FF);
        renderSettings.ambientEquatorColor = Color::Hex(0x404858FF);
        renderSettings.ambientGroundColor  = Color::Hex(0x201C18FF);

        // Непрозрачные кубы (пишут depth), колеблются сквозь плоскость z=0.
        const Color cubeCols[5] = {
            { 0.90f, 0.45f, 0.40f, 1 }, { 0.55f, 0.85f, 0.45f, 1 },
            { 0.45f, 0.65f, 0.95f, 1 }, { 0.95f, 0.85f, 0.40f, 1 },
            { 0.85f, 0.50f, 0.90f, 1 },
        };
        for (int i = 0; i < 5; ++i) {
            auto* c = Instantiate<BobCube>(cubeCols[i], (float)i * 1.1f);
            c->transform.SetPosition(Vec2{ -4.0f + (float)i * 2.0f,
                                           -1.0f + (float)(i % 3) });   // x, y; z колеблется
        }

        // Полупрозрачный "силовой щит" на z=0 - сэмплит _CameraDepthTexture,
        // светится у пересечения с кубами (DepthFade.shader).
        std::shared_ptr<Graphics::Material> fieldMat;
        if (auto sh = Assets::LoadShader("fres://DepthFade")) {
            fieldMat = std::make_shared<Graphics::Material>(sh);
            fieldMat->SetColor("_Tint",      Color{ 0.20f, 0.55f, 0.95f, 0.20f });
            fieldMat->SetColor("_EdgeColor", Color{ 0.70f, 0.95f, 1.00f, 1.0f });
            fieldMat->SetFloat("_EdgeWidth", 0.9f);
            FIRE2D_INFO("DepthFade material loaded. Key 1 = toggle depthTextureMode.");
        } else {
            FIRE2D_ERROR("DepthDemo: failed to load fres://DepthFade");
        }

        auto* field = Instantiate<GameObject>();
        auto* sr    = field->AddComponent<SpriteRenderer>();
        sr->SetTexture(Graphics::Texture::White());
        sr->size     = { 16.0f, 10.0f };
        sr->color    = Color::White();
        sr->material = fieldMat;                    // null -> built-in (нет эффекта)
        field->transform.SetPosition(Vec3{ 0.0f, 0.0f, 0.0f });  // плоскость z=0, лицом к камере

        Instantiate<DepthToggle>(cam);

        // "Показать только глубину" - debug post-fx (key 2). AddPostEffect ЗДЕСЬ
        // (OnLoad, НЕ Application::OnInit - первый scene-swap чистит post-стек).
        // Старт выключен; DepthVisualize сэмплит тот же _CameraDepthTexture.
        if (auto dv = Assets::LoadShader("fres://DepthVisualize")) {
            auto dvMat = std::make_shared<Graphics::Material>(dv);
            if (auto* fx = GetApplication()->AddPostEffect(dvMat, "depthview")) {
                fx->SetEnabled(false);
                Instantiate<DepthViewToggle>(fx);
            }
        }
    }
};

class DepthDemo : public Application {
public:
    DepthDemo()
        : Application(WindowDesc{ "Fire2D - DepthDemo (_CameraDepthTexture soft intersection)", 1280, 720 }) {}

    void OnInit() override {
        Assets::MountFres("DepthDemo.fres");
        Assets::Current()->EnableShaderHotReload(true);
        LoadScene(std::make_unique<DepthScene>());
    }
};

} // namespace

int main(int, char**) {
    DepthDemo demo;
    demo.Run();
    return 0;
}
