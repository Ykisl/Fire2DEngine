// Тени на живом устройстве: Render::ShadowPass (карта теней направленного
// света) + Scene::Render (SimpleLit принимает тень через GetLight).
//
// Сцена: белая плоскость y = 0 (4x4), красный куб (полусторона 0.25) на
// высоте 1, солнце под 45 градусов вдоль +X - тень куба на плоскости в
// x = +1. Ортокамера смотрит сверху вниз: мир [-2,2] -> кадр 64x64, ambient
// чёрный - в пикселе только солнце (плоскость освещена: NdotL = cos 45).

#include "TestHarness.h"

#include <Fire2D/Graphics/BuiltinShaders.h>
#include <Fire2D/Graphics/GraphicsContext.h>
#include <Fire2D/Graphics/Material.h>
#include <Fire2D/Graphics/Primitives.h>
#include <Fire2D/Graphics/RenderTexture.h>
#include <Fire2D/Graphics/ShadowMap.h>
#include <Fire2D/Math/Quat.h>
#include <Fire2D/Render/ShadowPass.h>
#include <Fire2D/RHI/IRenderDevice.h>
#include <Fire2D/Scene/Camera.h>
#include <Fire2D/Scene/GameObject.h>
#include <Fire2D/Scene/Light.h>
#include <Fire2D/Scene/MeshRenderer.h>
#include <Fire2D/Scene/Scene.h>

#include <array>
#include <cstdint>
#include <memory>

using namespace Fire2D;

namespace {

constexpr int kSize = 64;

std::shared_ptr<Graphics::Material> Lit(Color tint) {
    auto m = std::make_shared<Graphics::Material>(Graphics::BuiltinShaders::SimpleLit());
    m->SetColor("_Tint", tint);
    m->SetFloat("_Specular", 0.0f);
    return m;
}

struct Rig {
    RHI::IRenderDevice*                      device = nullptr;
    std::shared_ptr<Graphics::RenderTexture> rt;
    Scene                                    scene;
    Render::ShadowPass                       pass;
    Camera*                                  cam   = nullptr;
    Light*                                   sun   = nullptr;
    MeshRenderer*                            plane = nullptr;
    MeshRenderer*                            cube  = nullptr;

    explicit Rig(RHI::IRenderDevice* d, int cascades) : device(d) {
        rt  = Graphics::RenderTexture::CreateForCamera(kSize, kSize);
        cam = scene.Instantiate<GameObject>()->AddComponent<Camera>(4.0f);   // мир [-2,2]
        cam->SetViewport(kSize, kSize);
        cam->SetPosition(Math::Vec3{ 0.0f, 5.0f, 0.0f });
        cam->SetRotation(Math::Quat::Euler(-90.0f, 0.0f, 0.0f));          // вниз
        cam->MakeMain();
        scene.renderSettings.ambientMode     = AmbientMode::Flat;
        scene.renderSettings.ambientSkyColor = Color::Black();
        scene.renderSettings.shadowDistance  = 20.0f;
        scene.renderSettings.shadowCascades  = cascades;
        scene.renderSettings.shadowResolution = 512;

        plane = scene.Instantiate<GameObject>()->AddComponent<MeshRenderer>();
        plane->mesh     = Graphics::Primitives::LitPlane({ 4.0f, 4.0f }, Color::White());
        plane->material = Lit(Color::White());

        auto* cubeGo = scene.Instantiate<GameObject>();
        cubeGo->transform.localPosition = { 0.0f, 1.0f, 0.0f };
        cube = cubeGo->AddComponent<MeshRenderer>();
        cube->mesh     = Graphics::Primitives::LitCube({ 0.25f, 0.25f, 0.25f }, Color::White());
        cube->material = Lit(Color::Red());

        sun = Light::CreateDirectional(scene,
            Math::Quat::LookRotation(Math::Normalize(Math::Vec3{ 1.0f, -1.0f, 0.0f })));
        sun->shadows = LightShadows::Hard;
    }
    ~Rig() {
        pass.Invalidate();
        if (device) device->BindRenderTarget(nullptr);
        Graphics::SetMainCamera(nullptr);
    }
    void Render() {
        scene.Update(0.016f);
        Graphics::EnsureShadowMapBound();
        pass.Render(scene, cam, kSize, kSize);
        device->BindRenderTarget(rt->Handle());
        device->SetClearColor(Color{ 0, 0, 0, 1 });
        device->Clear(RHI::ClearFlag_Color | RHI::ClearFlag_Depth);
        scene.Render();
    }
    // Пиксель мировой точки плоскости (x, 0, z); ортокамера сверху: экран x = мир x.
    std::array<int, 4> At(float x, float z) {
        const Math::Vec3 s = cam->WorldToScreen(Math::Vec3{ x, 0.0f, z });
        const int px = int(s.x), py = kSize - 1 - int(s.y);   // экран Y вниз -> readback снизу
        uint8_t p[4] = { 0, 0, 0, 0 };
        device->ReadPixelsRGBA8(px, py, 1, 1, p);
        return { p[0], p[1], p[2], p[3] };
    }
};

bool Bright(const std::array<int, 4>& p) { return p[0] > 120 && p[1] > 120; }   // освещённая белая
bool Dark(const std::array<int, 4>& p)   { return p[0] < 25 && p[1] < 25; }

} // namespace

void RunShadowTests(RHI::IRenderDevice* device) {
    Test::Suite suite("Shadows");
    if (!device) return;

    for (int cascades : { 1, 4 }) {
        Rig r(device, cascades);

        r.sun->shadows = LightShadows::None;
        r.Render();
        CHECK_MSG(Bright(r.At(1.0f, 0.0f)), "no shadows: the plane under the cube's shadow spot is lit");

        r.sun->shadows = LightShadows::Hard;
        r.Render();
        CHECK_MSG(Dark(r.At(1.0f, 0.0f)), "hard: shadow of the cube at x = +1");
        CHECK_MSG(Bright(r.At(-1.0f, 0.0f)), "hard: the plane away from the shadow is lit");
        CHECK_MSG(Bright(r.At(1.0f, 1.2f)), "hard: no shadow beside the cube's shadow");
        CHECK(r.pass.Atlas() != nullptr);

        r.sun->shadows = LightShadows::Soft;
        r.Render();
        CHECK_MSG(Dark(r.At(1.0f, 0.0f)), "soft: shadow center is dark");
        CHECK_MSG(Bright(r.At(-1.0f, 0.0f)), "soft: lit plane stays lit (no acne)");

        r.sun->shadowStrength = 0.5f;
        r.Render();
        {
            const auto lit = r.At(-1.0f, 0.0f), half = r.At(1.0f, 0.0f);
            CHECK_MSG(half[0] > lit[0] / 4 && half[0] < lit[0] * 3 / 4,
                      "shadowStrength 0.5 leaves part of the light");
        }
        r.sun->shadowStrength = 1.0f;

        r.plane->receiveShadows = false;
        r.Render();
        CHECK_MSG(Bright(r.At(1.0f, 0.0f)), "receiveShadows = false: the plane ignores the shadow");
        r.plane->receiveShadows = true;

        r.cube->shadowCastingMode = ShadowCastingMode::Off;
        r.Render();
        CHECK_MSG(Bright(r.At(1.0f, 0.0f)), "shadowCastingMode Off: the cube casts nothing");

        r.cube->shadowCastingMode = ShadowCastingMode::ShadowsOnly;
        r.Render();
        {
            const auto center = r.At(0.0f, 0.0f);
            CHECK_MSG(Dark(r.At(1.0f, 0.0f)), "ShadowsOnly: the shadow is there");
            CHECK_MSG(Bright(center) && center[1] > 120, "ShadowsOnly: the cube itself is not drawn");
        }
        r.cube->shadowCastingMode = ShadowCastingMode::On;

        // Дальше shadowDistance (камера в 5 единицах) тени нет.
        r.scene.renderSettings.shadowDistance = 2.0f;
        r.Render();
        CHECK_MSG(Bright(r.At(1.0f, 0.0f)), "beyond shadowDistance: no shadow");
        r.scene.renderSettings.shadowDistance = 20.0f;

        // Свет без теней остаётся светом; выключенный свет теней не даёт.
        r.sun->SetEnabled(false);
        r.Render();
        CHECK_MSG(Dark(r.At(-1.0f, 0.0f)), "light disabled: nothing lit");
        r.sun->SetEnabled(true);
    }
}
