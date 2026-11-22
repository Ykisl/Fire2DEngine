// GPU Instancing demo - 5000 освещённых кубиков за ~6 draw calls через
// Graphics::DrawMeshInstanced + Primitives::LitCube + BuiltinShaders::SimpleLit()
// (вариант INSTANCING_ON включается сам; тот же материал годится и MeshRenderer'у).
//
// 17×17×17 = 4913 кубов, спин по Y, перспективная камера на (0,0,30).
// Без instancing'а это 4913 draw calls; со 1024-chunking - 5 chunks по 1024
// + 1 chunk на 793 = 6 draw calls. Это и есть весь смысл GPU instancing.
//
// Backward-compat: существующий Mesh::Draw() путь не изменился - все остальные
// demo (Triangle, Sprites, и т.д.) работают как раньше.

#include <Fire2D/Fire2D.h>
#include <Fire2D/Graphics/InstanceConstants.h>
#include <Fire2D/Graphics/RenderContext.h>
#include <Fire2D/Math/Mat4.h>
#include <Fire2D/Math/Vec3.h>

#include <cmath>
#include <vector>

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {

class InstancingRoot;

// Кастом-Renderer: эмитит instanced draw'ы для root'а. Материал opaque (SimpleLit,
// renderQueue<2500), так что попадает в OPAQUE pass (zwrite on).
class InstancingRenderer : public Renderer {
public:
    InstancingRoot* owner = nullptr;
    std::optional<Math::Bounds> WorldBounds() const override { return std::nullopt; }
    void Render(Graphics::RenderContext& ctx) override;
};

class InstancingRoot : public GameObject {
public:
    void OnStart() override {
        // Перспективная камера в (0, 0, 30), смотрит на origin.
        m_Camera.SetPerspective(60.0f, 0.1f, 200.0f)
                .SetPosition({ 0.0f, 0.0f, 30.0f })
                .LookAt({ 0.0f, 0.0f, 0.0f });
        m_Camera.backgroundColor = { 0.06f, 0.06f, 0.10f, 1.0f };  // фон экрана
        m_Camera.MakeMain();

        m_Mesh = Graphics::Primitives::LitCube({ 0.4f, 0.4f, 0.4f });
        m_Material = std::make_shared<Graphics::Material>(
            Graphics::BuiltinShaders::SimpleLit());
        m_Material->SetColor("_Tint", Color::Hex(0xB8D4FFFF));
        m_Material->SetFloat("_Smoothness", 0.6f);

        // Свет: солнце сверху-сбоку + ambient сцены.
        Scene& s = *GetScene();
        Light::CreateDirectional(s, Quat::Euler(-50.0f, -30.0f, 0.0f), Color::Hex(0xFFF0DCFF), 1.2f);
        s.renderSettings.ambientSkyColor     = Color::Hex(0x5A6E8CFF);
        s.renderSettings.ambientEquatorColor = Color::Hex(0x3A4250FF);
        s.renderSettings.ambientGroundColor  = Color::Hex(0x1E1A16FF);

        // Grid 17x17x17 = 4913. Распределён вокруг origin, spacing=1.0 ⇒ diameter ~17,
        // помещается в перспективный фрустум с 30-зум камерой.
        constexpr int kSide = 17;
        constexpr float kSpacing = 1.0f;
        const float kHalf = (kSide - 1) * 0.5f * kSpacing;
        m_BasePositions.reserve((std::size_t)(kSide * kSide * kSide));
        for (int z = 0; z < kSide; ++z) {
            for (int y = 0; y < kSide; ++y) {
                for (int x = 0; x < kSide; ++x) {
                    m_BasePositions.push_back({
                        x * kSpacing - kHalf,
                        y * kSpacing - kHalf,
                        z * kSpacing - kHalf,
                    });
                }
            }
        }
        m_Instances.resize(m_BasePositions.size());

        FIRE2D_INFO("InstancingDemo: " + std::to_string(m_Instances.size())
                    + " cubes, max-per-batch " + std::to_string(Graphics::kMaxInstancesPerBatch)
                    + " → " + std::to_string((m_Instances.size() + Graphics::kMaxInstancesPerBatch - 1)
                                              / Graphics::kMaxInstancesPerBatch)
                    + " draw calls");

        auto* r = AddComponent<InstancingRenderer>();
        r->owner = this;
        // Кэшируем material'у на rendererе чтобы Scene::Render клал её в OPAQUE
        // bucket по RenderQueue (SimpleLit - opaque, q<2500).
        r->material = m_Material;
    }

    void OnUpdate(float dt) override {
        m_Time += dt;

        // Cube spins on Y. Per-instance phase offset чтобы было анимировано
        // (одна и та же rotation для всех ничего интересного не покажет).
        for (std::size_t i = 0; i < m_BasePositions.size(); ++i) {
            const Vec3& p = m_BasePositions[i];
            const float phase = (float)i * 0.013f;
            const Mat4 R = Mat4::RotationY(m_Time * 1.0f + phase);
            const Mat4 T = Mat4::Translation(p);
            // model = T * R (column-major: применяется как T * (R * vert))
            m_Instances[i] = T * R;
        }
    }

private:
    friend class InstancingRenderer;
    Graphics::BaseCamera                  m_Camera;
    std::shared_ptr<Graphics::Mesh>     m_Mesh;
    std::shared_ptr<Graphics::Material> m_Material;
    std::vector<Vec3>                   m_BasePositions;
    std::vector<Mat4>                   m_Instances;
    float                               m_Time = 0.0f;
};

void InstancingRenderer::Render(Graphics::RenderContext& ctx) {
    if (!owner || !owner->m_Mesh || !owner->m_Material) return;
    // raw draw - дренить накопленные батчи перед нашим draw'ом.
    ctx.FlushBatches();
    Graphics::DrawMeshInstanced(*owner->m_Mesh, *owner->m_Material, owner->m_Instances);
}

class InstancingScene : public Scene {
public:
    void OnLoad() override {
        Instantiate<InstancingRoot>();
    }
};

class InstancingDemo : public Application {
public:
    InstancingDemo()
        : Application(WindowDesc{ "Fire2D - GPU Instancing Demo (4913 cubes)", 1280, 720 }) {}

    void OnInit() override {
        LoadScene(std::make_unique<InstancingScene>());
    }
};

} // namespace

int main(int, char**) {
    InstancingDemo demo;
    demo.Run();
    return 0;
}
