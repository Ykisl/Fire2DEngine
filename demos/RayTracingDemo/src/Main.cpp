// RayTracingDemo - аппаратная трассировка лучей (DXR, Direct3D 12).
//
// Сцена из MeshRenderer'ов (SimpleLit) каждый кадр уходит в
// RayTracingAccelerationStructure (AddRayTracingInstances: меши, материалы, свет),
// шейдер assets/Shaders/RayTraced.raytrace рисует кадр лучами в RWTexture2D:
// тени от каждого источника, отражения (до двух отскоков), небо. Картинка
// показывается UI Image на весь экран; растровая сцена (тот же SimpleLit) -
// для сравнения A/B.
//
// Нет трассировки (OpenGL, видеокарта без DXR, FIRE2D_RAYTRACING=0) - демо
// остаётся растровым, причина - в заголовке окна.
//
// Управление: ЛКМ + мышь - вращать камеру, колесо - зум,
//   1 - трассировка / растр, 2 - тени, 3 - отражения (0 / 1 / 2 отскока),
//   4 - половинное разрешение трассировки, Space - пауза анимации.

#include <Fire2D/Fire2D.h>
#include <Fire2D/Graphics/RenderLayerMask.h>

#include <array>
#include <cmath>
#include <cstdio>
#include <vector>

using namespace Fire2D;
using namespace Fire2D::UI;
using namespace Fire2D::Math;

namespace {

constexpr int kMarkerLayer = 2;   // светящиеся маркеры огней: видны, но не дают тени

std::shared_ptr<Graphics::Material> LitMaterial(Color tint, float smoothness, float metallic = 0.0f) {
    auto m = std::make_shared<Graphics::Material>(Graphics::BuiltinShaders::SimpleLit());
    m->SetColor("_Tint", tint);
    m->SetFloat("_Smoothness", smoothness);
    m->SetFloat("_Metallic", metallic);
    return m;
}

std::shared_ptr<Graphics::Texture> CheckerTexture() {
    return Assets::GetOrCreateTexture("raytracingdemo:checker", [] {
        constexpr uint32_t N = 64;
        std::vector<uint8_t> px(N * N * 4);
        for (uint32_t y = 0; y < N; ++y)
            for (uint32_t x = 0; x < N; ++x) {
                const uint8_t v = ((x / 32) + (y / 32)) % 2 == 0 ? 70 : 190;
                uint8_t* p = &px[(y * N + x) * 4];
                p[0] = v; p[1] = uint8_t(v * 0.95f); p[2] = uint8_t(v * 0.88f); p[3] = 255;
            }
        Graphics::TextureOptions o;
        o.wrapU = o.wrapV = RHI::TextureWrap::Repeat;
        o.mipmaps = true;
        return Graphics::Texture::FromPixels(px.data(), N, N, RHI::PixelFormat::RGBA8, o);
    });
}

class OrbitCamera : public GameObject {
public:
    Camera* cam = nullptr;
    bool    autoRotate = true;

    void OnInit() override {
        cam = AddComponent<Camera>();
        cam->SetPerspective(55.0f, 0.1f, 200.0f);
        cam->backgroundColor = Color::Hex(0x8FA9C8FF);
        cam->MakeMain();
        Apply();
    }
    void OnLateUpdate(float dt) override {
        if (Input::IsMouseDown(Input::MouseButton::Left)) {
            const Vec2 d = Input::MouseDelta();
            m_Yaw  -= d.x * 0.25f;
            m_Pitch = Clamp(m_Pitch - d.y * 0.25f, -5.0f, 80.0f);
        } else if (autoRotate) {
            m_Yaw += dt * 5.0f;
        }
        m_Distance = Clamp(m_Distance - Input::MouseWheel() * 0.6f, 3.0f, 20.0f);
        Apply();
    }

private:
    void Apply() {
        const float yaw = m_Yaw * Deg2Rad, pitch = m_Pitch * Deg2Rad;
        const Vec3 target{ 0.0f, 0.8f, 0.0f };
        const Vec3 offset{ std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch) };
        cam->SetPosition(target + offset * m_Distance).LookAt(target);
    }
    float m_Yaw = 30.0f, m_Pitch = 20.0f, m_Distance = 8.0f;
};

// Сцена: пол, зеркальная сфера, глянцевые кубы, колонны, огни.
class World : public GameObject {
public:
    std::array<Light*, 2> points{};
    GameObject*           spinner = nullptr;
    GameObject*           bobber  = nullptr;

    void OnStart() override {
        Scene& s = *GetScene();
        s.renderSettings.ambientSkyColor     = Color::Hex(0x6E86A8FF);
        s.renderSettings.ambientEquatorColor = Color::Hex(0x4A5262FF);
        s.renderSettings.ambientGroundColor  = Color::Hex(0x2A241EFF);

        auto floorMat = LitMaterial(Color::White(), 0.55f);
        floorMat->SetTexture("_MainTex", CheckerTexture());
        Add(Graphics::Primitives::LitPlane({ 16.0f, 16.0f }, Color::White(), { 8.0f, 8.0f }), floorMat, {});

        auto sphere = Graphics::Primitives::LitSphere(0.5f, 48, 24);
        Add(sphere, LitMaterial(Color::Hex(0xE8E8F0FF), 0.98f, 1.0f), { 0.0f, 1.0f, 0.0f }, 1.9f);         // зеркало
        Add(sphere, LitMaterial(Color::Hex(0xF0C060FF), 0.85f, 1.0f), { 2.3f, 0.55f, 1.4f }, 1.1f);        // золото
        bobber = Add(sphere, LitMaterial(Color::Hex(0x3080E0FF), 0.6f), { -2.2f, 0.6f, 1.6f }, 1.2f);   // пластик

        auto cube = Graphics::Primitives::LitCube({ 0.5f, 0.5f, 0.5f });
        spinner = Add(cube, LitMaterial(Color::Hex(0xD03030FF), 0.75f), { -1.8f, 0.6f, -1.3f }, 1.2f);
        Add(cube, LitMaterial(Color::Hex(0x40B060FF), 0.3f), { 2.4f, 0.4f, -1.6f }, 0.8f);
        for (float x : { -3.6f, 3.6f })
            for (float z : { -3.6f, 3.6f }) {
                GameObject* column = Add(cube, LitMaterial(Color::Hex(0xC8C0B0FF), 0.2f), { x, 1.5f, z }, 1.0f);
                column->transform.localScale = { 0.5f, 3.0f, 0.5f };
            }

        Light::CreateDirectional(s, Quat::Euler(-42.0f, -30.0f, 0.0f), Color::Hex(0xFFEED8FF), 1.2f);
        const Color colors[2] = { Color::Hex(0xFF6A3CFF), Color::Hex(0x4CB4FFFF) };
        auto marker = Graphics::Primitives::LitSphere(0.07f, 16, 8);
        for (int i = 0; i < 2; ++i) {
            points[i] = Light::CreatePoint(s, {}, 7.0f, colors[i], 4.0f);
            auto* mr = points[i]->gameObject->AddComponent<MeshRenderer>();
            mr->mesh = marker;
            auto glow = LitMaterial(Color::Black(), 0.0f);
            glow->SetColor("_EmissionColor", colors[i]);
            mr->material = glow;
            mr->renderLayer = kMarkerLayer;
            markers.push_back(mr);
        }
    }

    void Animate(float t) {
        for (int i = 0; i < 2; ++i) {
            const float a = t * 0.6f + float(i) * Pi;
            points[i]->gameObject->transform.SetPosition(
                Vec3{ std::cos(a) * 3.0f, 1.4f + 0.4f * std::sin(t * 1.1f + float(i)), std::sin(a) * 3.0f });
        }
        spinner->transform.SetRotation(Quat::Euler(t * 25.0f, t * 40.0f, 0.0f));
        bobber->transform.SetPosition(Vec3{ -2.2f, 0.6f + 0.35f * std::abs(std::sin(t * 1.7f)), 1.6f });
    }

    std::vector<MeshRenderer*> markers;

private:
    GameObject* Add(std::shared_ptr<Graphics::Mesh> mesh, std::shared_ptr<Graphics::Material> material,
                    Vec3 position, float scale = 1.0f) {
        auto* go = GetScene()->Instantiate<GameObject>();
        auto* mr = go->AddComponent<MeshRenderer>();
        mr->mesh     = std::move(mesh);
        mr->material = std::move(material);
        go->transform.SetPosition(position);
        go->transform.localScale = { scale, scale, scale };
        return go;
    }
};

// Трассировка кадра: после всех OnLateUpdate (камера уже на месте) -
// сцена -> структура -> Dispatch в текстуру, которую показывает UI Image.
class RayTracer : public GameObject {
public:
    RayTracer(World* world, OrbitCamera* orbit) : m_World(world), m_Orbit(orbit) {}

    void OnStart() override {
        m_Supported = Graphics::IsFeatureSupported(RHI::DeviceFeature::RayTracing);
        m_Shader    = Assets::LoadRayTracingShader("fres://Shaders/RayTraced");
        if (!m_Shader) m_Supported = false;
        if (m_Shader) {
            m_Shader->SetColor("_SkyTop", Color::Hex(0x4F7FC0FF));
            m_Shader->SetColor("_SkyHorizon", Color::Hex(0xC8D6E6FF));
        }

        auto* canvas = GetScene()->Instantiate<Canvas>();
        canvas->uiScaleMode = UiScaleMode::ConstantPixelSize;
        auto* go = GetScene()->Instantiate<GameObject>();
        go->SetParent(canvas);
        auto* rt = go->AddComponent<RectTransform>();
        rt->anchorMin = { 0.0f, 0.0f };
        rt->anchorMax = { 1.0f, 1.0f };
        rt->sizeDelta = { 0.0f, 0.0f };
        m_Image = go->AddComponent<Image>();

        if (!m_Supported) {
            m_Enabled = false;
            FIRE2D_WARN("RayTracingDemo: hardware ray tracing is not available - showing the raster scene");
        }
        FIRE2D_INFO("RayTracingDemo: 1 ray tracing / raster, 2 shadows, 3 reflections, 4 half resolution, "
                    "LMB drag - orbit, wheel - zoom, Space - pause");
    }

    void OnUpdate(float dt) override {
        using Input::Key;
        if (Input::IsKeyPressed(Key::Num1) && m_Supported) m_Enabled = !m_Enabled;
        if (Input::IsKeyPressed(Key::Num2)) m_Shadows = !m_Shadows;
        if (Input::IsKeyPressed(Key::Num3)) m_Bounces = (m_Bounces + 1) % 3;
        if (Input::IsKeyPressed(Key::Num4)) m_Half = !m_Half;
        if (Input::IsKeyPressed(Key::Space)) { m_Paused = !m_Paused; m_Orbit->autoRotate = !m_Paused; }
        if (!m_Paused) m_Time += dt;
        m_World->Animate(m_Time);
        m_FrameTime = m_FrameTime * 0.95f + dt * 0.05f;
    }

    void OnLateUpdate(float) override {
        Application* app = GetScene()->GetApplication();
        const uint32_t w = std::max(1u, app->GetGraphicsOutput().Width()  / (m_Half ? 2u : 1u));
        const uint32_t h = std::max(1u, app->GetGraphicsOutput().Height() / (m_Half ? 2u : 1u));

        bool traced = false;
        if (m_Enabled) {
            if (!m_Output || m_Output->Width() != w || m_Output->Height() != h) {
                Graphics::RenderTextureOptions o;
                o.colorFormat = RHI::PixelFormat::RGBA16F;
                o.randomWrite = true;
                o.debugName   = "RayTracedFrame";
                m_Output = Graphics::RenderTexture::Create(w, h, o);
            }
            m_Structure.ClearInstances();
            AddRayTracingInstances(m_Structure, *GetScene(), ~RenderLayerMask::Bit(kMarkerLayer));
            Graphics::RayTracingInstanceSettings marker;
            marker.mask = 0x02;   // видны лучам камеры и отражений, не заслоняют свет
            for (MeshRenderer* mr : m_World->markers) AddRayTracingInstance(m_Structure, *mr, marker);
            m_Structure.Build();

            m_Shader->SetAccelerationStructure("_RaytracingAccelerationStructure", m_Structure);
            m_Shader->SetTexture("_Output", m_Output);
            m_Shader->SetInt("_Shadows", m_Shadows ? 1 : 0);
            m_Shader->SetInt("_MaxBounces", m_Bounces);
            traced = m_Output && m_Shader->Dispatch("Raygen", w, h, 1, m_Orbit->cam);
        }
        // Трассировка - картинка поверх; растровую сцену камера тогда не рисует (только UI).
        m_Image->texture = traced ? m_Output->AsTexture() : nullptr;
        m_Image->SetEnabled(traced);
        m_Orbit->cam->cullingMask = traced ? RenderLayerMask::GetMask({ "UI" }) : RenderLayerMask::Everything();

        m_TitleTimer -= m_FrameTime;
        if (m_TitleTimer <= 0.0f) {
            m_TitleTimer = 0.5f;
            char title[256];
            if (!m_Supported) {
                std::snprintf(title, sizeof title, "Fire2D - RayTracingDemo | raster (no hardware ray tracing on this "
                              "device) | %.1f ms", m_FrameTime * 1000.0f);
            } else {
                std::snprintf(title, sizeof title,
                              "Fire2D - RayTracingDemo | %s | shadows %s | reflections %d | %ux%u | %u instances | %.1f ms",
                              traced ? "ray traced (DXR)" : "raster", m_Shadows ? "on" : "off", m_Bounces, w, h,
                              m_Structure.BuiltInstanceCount(), m_FrameTime * 1000.0f);
            }
            app->GetWindowGraphicsOutput()->SetTitle(title);
        }
    }

private:
    World*                                      m_World;
    OrbitCamera*                                m_Orbit;
    std::shared_ptr<Graphics::RayTracingShader> m_Shader;
    Graphics::RayTracingAccelerationStructure   m_Structure;
    std::shared_ptr<Graphics::RenderTexture>    m_Output;
    Image*                                      m_Image = nullptr;
    bool  m_Supported = false, m_Enabled = true, m_Shadows = true, m_Half = false, m_Paused = false;
    int   m_Bounces    = 2;
    float m_Time       = 0.0f;
    float m_FrameTime  = 1.0f / 60.0f;
    float m_TitleTimer = 0.0f;
};

class RayTracingScene : public Scene {
public:
    void OnLoad() override {
        RenderLayerMask::SetLayerName(kMarkerLayer, "LightMarkers");
        auto* orbit = Instantiate<OrbitCamera>();
        auto* world = Instantiate<World>();
        Instantiate<RayTracer>(world, orbit);   // последним: его OnLateUpdate - после камеры
    }
    void OnUnload() override {}
};

class RayTracingDemo : public Application {
public:
    RayTracingDemo() : Application(WindowDesc{ "Fire2D - RayTracingDemo", 1280, 720 }) {}
    void OnInit() override {
        Assets::MountFres("RayTracingDemo.fres");
        LoadScene(std::make_unique<RayTracingScene>());
    }
};

} // namespace

int main(int, char**) {
    RayTracingDemo demo;
    demo.Run();
    return 0;
}
