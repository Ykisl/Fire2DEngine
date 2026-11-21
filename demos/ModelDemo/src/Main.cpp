// ModelDemo - 3D-модели из glTF / OBJ / FBX + освещение (SimpleLit).
//
//   assets/Models/Crystals.gltf (+ .bin) - иерархия узлов, плоские грани, PBR + эмиссия
//   assets/Models/Torus.obj (+ .mtl)     - гладкие нормали, текстура-ссылка Textures/Stripes.png
//   assets/Models/Column.fbx             - ASCII FBX в Z-up и сантиметрах, 2 материала
// Все три пекутся Fire2DMeshc в .fmesh (fire2d_add_assets) и грузятся одной
// строкой: Assets::LoadModel("fres://Models/Torus").
//
// Свет: солнце (Directional, мягкие каскадные тени) + три цветных Point,
// облетающих сцену, ambient сцены (Scene::renderSettings). Кольцо сфер -
// Graphics::DrawMeshInstanced тем же материалом SimpleLit (вариант
// INSTANCING_ON включается сам; тень instanced-отрисовка не отбрасывает).
//
// Управление: ЛКМ + мышь - вращать камеру, колесо - зум,
//   1 - солнце, 2 - цветные огни, 3 - ambient Flat/Trilight,
//   4 - кольцо instanced-сфер, 5 - тени солнца Soft/Hard/None,
//   6 - HDR-обработка кадра (ACES + bloom) вкл/выкл, 7 - экранный AO вкл/выкл,
//   Space - пауза анимации.
//
// Кадр - linear-пайплайн + HDR (Camera.allowHDR): маркеры огней светятся
// ярче 1 (HDRColor, +2 стопа) и дают ореол bloom, тонмаппер ACES. Вид кадра
// (тонмаппер, bloom, AO) - глобальный объём сцены (Volume + профиль override'ов).

#include <Fire2D/Fire2D.h>
#include <Fire2D/Graphics/RenderContext.h>

#include <array>
#include <cmath>
#include <vector>

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {

std::shared_ptr<Graphics::Material> LitMaterial(Color tint, float smoothness = 0.5f, float specular = 0.5f) {
    auto m = std::make_shared<Graphics::Material>(Graphics::BuiltinShaders::SimpleLit());
    m->SetColor("_Tint", tint);
    m->SetFloat("_Smoothness", smoothness);
    m->SetFloat("_Specular", specular);
    return m;
}

// Процедурная шахматка для пола (повтор по UV).
std::shared_ptr<Graphics::Texture> CheckerTexture() {
    return Assets::GetOrCreateTexture("modeldemo:checker", [] {
        constexpr uint32_t N = 64;
        std::vector<uint8_t> px(N * N * 4);
        for (uint32_t y = 0; y < N; ++y)
            for (uint32_t x = 0; x < N; ++x) {
                const bool dark = ((x / 32) + (y / 32)) % 2 == 0;
                const uint8_t v = dark ? 92 : 168;
                uint8_t* p = &px[(y * N + x) * 4];
                p[0] = v; p[1] = uint8_t(v * 0.96f); p[2] = uint8_t(v * 0.9f); p[3] = 255;
            }
        Graphics::TextureOptions o;
        o.wrapU = o.wrapV = RHI::TextureWrap::Repeat;
        o.mipmaps = true;
        return Graphics::Texture::FromPixels(px.data(), N, N, RHI::PixelFormat::RGBA8, o);
    });
}

// Кольцо сфер одним instanced-вызовом.
class SphereRing : public Renderer {
public:
    std::shared_ptr<Graphics::Mesh> mesh;
    std::vector<Mat4>                instances;

    std::optional<Math::Bounds> WorldBounds() const override { return std::nullopt; }
    void Render(Graphics::RenderContext& ctx) override {
        if (!mesh || !material || instances.empty()) return;
        ctx.FlushBatches();
        Graphics::DrawMeshInstanced(*mesh, *material, instances);
    }
};

class OrbitCamera : public GameObject {
public:
    void OnInit() override {
        m_Cam = AddComponent<Camera>();
        m_Cam->SetPerspective(55.0f, 0.1f, 200.0f);
        m_Cam->backgroundColor = Color::Hex(0x10141CFF);
        m_Cam->allowHDR = true;
        m_Cam->MakeMain();
        Apply();
    }
    void OnLateUpdate(float dt) override {
        if (Input::IsMouseDown(Input::MouseButton::Left)) {
            const Vec2 d = Input::MouseDelta();
            m_Yaw   -= d.x * 0.25f;
            m_Pitch  = Clamp(m_Pitch - d.y * 0.25f, -10.0f, 80.0f);
        } else if (m_Auto) {
            m_Yaw += dt * 6.0f;
        }
        m_Distance = Clamp(m_Distance - Input::MouseWheel() * 0.6f, 3.0f, 20.0f);
        Apply();
    }
    bool m_Auto = true;

    Camera* Cam() const { return m_Cam; }

private:
    void Apply() {
        const float yaw = m_Yaw * Deg2Rad, pitch = m_Pitch * Deg2Rad;
        const Vec3 target{ 0.0f, 0.9f, 0.0f };
        const Vec3 offset{ std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch) };
        m_Cam->SetPosition(target + offset * m_Distance).LookAt(target);
    }
    Camera* m_Cam      = nullptr;
    float   m_Yaw      = 25.0f;
    float   m_Pitch    = 22.0f;
    float   m_Distance = 8.5f;
};

class Director : public GameObject {
public:
    void OnStart() override {
        Scene& s = *GetScene();
        m_Orbit = s.Instantiate<OrbitCamera>();

        // Вид кадра - глобальный объём: тонмаппер ACES + bloom, экранный AO
        // (затенение углов и стыков).
        auto& profile = *Volume::CreateGlobal(s)->profile;
        m_Tonemapping = &profile.Add<Graphics::Tonemapping>();
        m_Tonemapping->mode.Override(Graphics::TonemappingMode::ACES);
        m_Bloom = &profile.Add<Graphics::Bloom>();
        m_Bloom->intensity.Override(0.8f);
        m_Ao = &profile.Add<Graphics::AmbientOcclusion>();
        m_Ao->intensity.Override(1.0f);
        m_Ao->radius.Override(0.6f);

        // Ambient: прохладное небо, тёмная земля.
        s.renderSettings.ambientSkyColor     = Color::Hex(0x5A6E8CFF);
        s.renderSettings.ambientEquatorColor = Color::Hex(0x3A4250FF);
        s.renderSettings.ambientGroundColor  = Color::Hex(0x1E1A16FF);

        // Пол.
        {
            auto* floor = s.Instantiate<GameObject>()->AddComponent<MeshRenderer>();
            floor->mesh = Graphics::Primitives::LitPlane({ 14.0f, 14.0f }, Color::White(), { 7.0f, 7.0f });
            auto mat = LitMaterial(Color::White(), 0.35f, 0.3f);
            mat->SetTexture("_MainTex", CheckerTexture());
            floor->material = mat;
        }

        // Модели из трёх форматов.
        auto place = [&](const char* uri, Vec3 pos, float scale, float yawDeg) -> GameObject* {
            auto model = Assets::LoadModel(uri);
            if (!model) { FIRE2D_ERROR(std::string("ModelDemo: cannot load ") + uri); return nullptr; }
            auto* go = s.Instantiate<GameObject>();
            go->AddComponent<MeshRenderer>()->SetModel(*model);
            go->transform.SetPosition(pos);
            go->transform.localScale = { scale, scale, scale };
            go->transform.SetRotation(Quat::Euler(0.0f, yawDeg, 0.0f));
            m_Keep.push_back(model);
            return go;
        };
        place("fres://Models/Column",   { -2.4f, 0.0f, -1.4f }, 1.0f,  0.0f);
        place("fres://Models/Column",   {  2.4f, 0.0f, -1.4f }, 1.0f, 15.0f);
        place("fres://Models/Crystals", {  0.0f, 0.35f, 0.0f }, 1.4f,  0.0f);
        m_Torus = place("fres://Models/Torus", { 0.0f, 1.0f, -2.2f }, 1.3f, 0.0f);

        // Солнце.
        m_Sun = Light::CreateDirectional(s, Quat::Euler(-48.0f, -35.0f, 0.0f), Color::Hex(0xFFE8C8FF), 1.1f);
        m_Sun->shadows        = LightShadows::Soft;
        m_Sun->shadowStrength = 0.85f;
        s.renderSettings.shadowDistance = 30.0f;

        // Три цветных огня + светящиеся сферы-маркеры.
        const Color colors[3] = { Color::Hex(0xFF5A3CFF), Color::Hex(0x3CFFB4FF), Color::Hex(0x5A78FFFF) };
        auto marker = Graphics::Primitives::LitSphere(0.08f, 16, 8);
        for (int i = 0; i < 3; ++i) {
            Light* l = Light::CreatePoint(s, {}, 6.0f, colors[i], 3.0f);
            auto* mr = l->gameObject->AddComponent<MeshRenderer>();
            mr->mesh = marker;
            mr->shadowCastingMode = ShadowCastingMode::Off;   // маркер огня - не предмет
            auto glow = LitMaterial(Color::Black(), 0.0f, 0.0f);
            glow->SetColor("_EmissionColor", HDRColor(colors[i], 2.0f));   // ярче 1 - bloom
            mr->material = glow;
            m_Points[i] = l;
        }

        // Кольцо instanced-сфер.
        m_Ring = s.Instantiate<GameObject>()->AddComponent<SphereRing>();
        m_Ring->mesh     = Graphics::Primitives::LitSphere(0.18f, 20, 10);
        m_Ring->material = LitMaterial(Color::Hex(0xD8D8E0FF), 0.85f, 0.6f);
        m_Ring->material->SetFloat("_Metallic", 0.6f);
        m_Ring->instances.resize(48);

        FIRE2D_INFO("ModelDemo: LMB drag - orbit, wheel - zoom, 1 sun, 2 lights, "
                    "3 ambient mode, 4 instanced ring, 5 sun shadows, 6 HDR grading, 7 AO, Space - pause");
    }

    void OnUpdate(float dt) override {
        Scene& s = *GetScene();
        if (Input::IsKeyPressed(Input::Key::Space)) { m_Paused = !m_Paused; m_Orbit->m_Auto = !m_Paused; }
        if (Input::IsKeyPressed(Input::Key::Num1)) m_Sun->SetEnabled(!m_Sun->IsEnabled());
        if (Input::IsKeyPressed(Input::Key::Num2))
            for (Light* l : m_Points) l->gameObject->SetActive(!l->gameObject->IsActiveSelf());
        if (Input::IsKeyPressed(Input::Key::Num3)) {
            auto& rs = s.renderSettings;
            rs.ambientMode = rs.ambientMode == AmbientMode::Trilight ? AmbientMode::Flat : AmbientMode::Trilight;
        }
        if (Input::IsKeyPressed(Input::Key::Num4)) m_Ring->SetEnabled(!m_Ring->IsEnabled());
        if (Input::IsKeyPressed(Input::Key::Num6)) {   // галочки override'ов в профиле
            m_Tonemapping->active = !m_Tonemapping->active;
            m_Bloom->active       = m_Tonemapping->active;
        }
        if (Input::IsKeyPressed(Input::Key::Num7)) m_Ao->active = !m_Ao->active;
        if (Input::IsKeyPressed(Input::Key::Num5)) {
            m_Sun->shadows = m_Sun->shadows == LightShadows::Soft ? LightShadows::Hard
                           : m_Sun->shadows == LightShadows::Hard ? LightShadows::None
                                                                  : LightShadows::Soft;
        }
        if (!m_Paused) m_Time += dt;

        for (int i = 0; i < 3; ++i) {
            const float a = m_Time * 0.7f + float(i) * Tau / 3.0f;
            m_Points[i]->gameObject->transform.SetPosition(
                Vec3{ std::cos(a) * 2.6f, 0.7f + 0.35f * std::sin(m_Time * 1.3f + float(i)), std::sin(a) * 2.6f });
        }
        if (m_Torus) {
            m_Torus->transform.SetRotation(Quat::Euler(65.0f, m_Time * 40.0f, 0.0f));
        }
        const size_t n = m_Ring->instances.size();
        for (size_t i = 0; i < n; ++i) {
            const float a = Tau * float(i) / float(n) + m_Time * 0.15f;
            const float y = 0.18f + 0.12f * (0.5f + 0.5f * std::sin(m_Time * 2.0f + float(i) * 0.5f));
            m_Ring->instances[i] = Mat4::Translation({ std::cos(a) * 5.2f, y, std::sin(a) * 5.2f });
        }
    }

private:
    OrbitCamera* m_Orbit = nullptr;
    Graphics::Tonemapping*      m_Tonemapping = nullptr;
    Graphics::Bloom*            m_Bloom       = nullptr;
    Graphics::AmbientOcclusion* m_Ao          = nullptr;
    Light*       m_Sun   = nullptr;
    std::array<Light*, 3> m_Points{};
    SphereRing*  m_Ring  = nullptr;
    GameObject*  m_Torus = nullptr;
    std::vector<std::shared_ptr<Graphics::Model>> m_Keep;
    float        m_Time   = 0.0f;
    bool         m_Paused = false;
};

class ModelScene : public Scene {
public:
    void OnLoad() override { Instantiate<Director>(); }
};

class ModelDemo : public Application {
public:
    ModelDemo() : Application(WindowDesc{ "Fire2D - ModelDemo (glTF / OBJ / FBX + lighting)", 1280, 720 }) {}

    void OnInit() override {
        // Linear-пайплайн: свет складывается в линейном пространстве (и нужен HDR).
        Graphics::ColorPipeline::SetLinearEnabled(true);
        Assets::MountFres("ModelDemo.fres");
        LoadScene(std::make_unique<ModelScene>());
    }
};

} // namespace

int main(int, char**) {
    ModelDemo demo;
    demo.Run();
    return 0;
}
