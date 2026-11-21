// Экранный AO на живом устройстве: override AmbientOcclusion глобального объёма
// (Volume -> VolumeManager::Evaluate -> стек камеры) + Render::DepthNormalsPass +
// Graphics::AmbientOcclusionRenderer (GTAO) -> глобальная текстура, SimpleLit
// гасит ею окружающий свет (GetAmbientOcclusion).
//
// Сцена: белая плоскость y = 0 (6x6), куб (полусторона 0.4) стоит на ней в
// (1, 0.4, -1) - не по центру ни по x, ни по z (перевёрнутая текстура AO дала бы
// затенение не там). Перспективная камера сверху под углом. Ambient - ровный белый,
// источников нет: пиксель плоскости = albedo * ambient * AO.

#include "TestHarness.h"

#include <Fire2D/Graphics/AmbientOcclusionRenderer.h>
#include <Fire2D/Graphics/BuiltinShaders.h>
#include <Fire2D/Graphics/GraphicsContext.h>
#include <Fire2D/Graphics/Material.h>
#include <Fire2D/Graphics/Primitives.h>
#include <Fire2D/Graphics/RenderTexture.h>
#include <Fire2D/Graphics/ShadowMap.h>
#include <Fire2D/Math/Quat.h>
#include <Fire2D/Render/DepthNormalsPass.h>
#include <Fire2D/RHI/IRenderDevice.h>
#include <Fire2D/Scene/Camera.h>
#include <Fire2D/Scene/GameObject.h>
#include <Fire2D/Scene/Light.h>
#include <Fire2D/Scene/MeshRenderer.h>
#include <Fire2D/Scene/Scene.h>
#include <Fire2D/Scene/Volume.h>

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>

using namespace Fire2D;

namespace {

constexpr int kW = 160, kH = 120;

std::shared_ptr<Graphics::Material> Lit(Color tint, Color emission = Color::Black()) {
    auto m = std::make_shared<Graphics::Material>(Graphics::BuiltinShaders::SimpleLit());
    m->SetColor("_Tint", tint);
    m->SetFloat("_Specular", 0.0f);
    m->SetColor("_EmissionColor", emission);
    return m;
}

struct Rig {
    RHI::IRenderDevice*                      device = nullptr;
    std::shared_ptr<Graphics::RenderTexture> rt;
    Scene                                    scene;
    Render::DepthNormalsPass                 prepass;
    Graphics::AmbientOcclusionRenderer       ao;
    Camera*                                  cam   = nullptr;
    MeshRenderer*                            plane = nullptr;
    MeshRenderer*                            cube  = nullptr;
    Volume*                                  volume   = nullptr;
    Graphics::AmbientOcclusion*              aoParams = nullptr;   // override профиля объёма

    explicit Rig(RHI::IRenderDevice* d) : device(d) {
        rt  = Graphics::RenderTexture::CreateForCamera(kW, kH);
        cam = Camera::CreatePerspective(scene, 60.0f, 0.1f, 50.0f);
        cam->SetViewport(kW, kH);
        cam->SetPosition(Math::Vec3{ 0.0f, 6.0f, 4.0f }).LookAt({ 0.0f, 0.0f, -0.5f });
        volume   = Volume::CreateGlobal(scene);
        aoParams = &volume->profile->Add<Graphics::AmbientOcclusion>();
        aoParams->intensity.Override(1.5f);
        aoParams->radius.Override(0.8f);
        scene.renderSettings.ambientMode      = AmbientMode::Flat;
        scene.renderSettings.ambientSkyColor  = Color::White();
        scene.renderSettings.ambientIntensity = 1.0f;

        plane = scene.Instantiate<GameObject>()->AddComponent<MeshRenderer>();
        plane->mesh     = Graphics::Primitives::LitPlane({ 6.0f, 6.0f }, Color::White());
        plane->material = Lit(Color::White());

        auto* cubeGo = scene.Instantiate<GameObject>();
        cubeGo->transform.localPosition = { 1.0f, 0.4f, -1.0f };
        cube = cubeGo->AddComponent<MeshRenderer>();
        cube->mesh     = Graphics::Primitives::LitCube({ 0.4f, 0.4f, 0.4f }, Color::White());
        cube->material = Lit(Color::White());
    }
    ~Rig() {
        prepass.Invalidate();
        ao.Invalidate();
        Graphics::SetGlobalTexture(Graphics::kAmbientOcclusionTextureName, nullptr);
        if (device) device->BindRenderTarget(nullptr);
        Graphics::SetMainCamera(nullptr);
    }
    // withAo - как RenderPipeline: объёмы -> стек камеры; AO активен - проход
    // глубины и нормалей + GTAO до кадра.
    void Render(bool withAo) {
        scene.Update(0.016f);
        Graphics::EnsureShadowMapBound();
        Graphics::SetGlobalTexture(Graphics::kAmbientOcclusionTextureName, nullptr);
        scene.VolumeMgr().Evaluate(cam->volumeStack, cam->Position(), cam->volumeLayerMask);
        const auto& settings = cam->volumeStack.Get<Graphics::AmbientOcclusion>();
        if (withAo && settings.IsActive() && prepass.Render(scene, *cam, kW, kH)) {
            auto tex = ao.Render(prepass.Normals(), prepass.Depth(), kW, kH, settings, *cam);
            Graphics::SetGlobalTexture(Graphics::kAmbientOcclusionTextureName, tex);
        }
        device->BindRenderTarget(rt->Handle());
        device->SetClearColor(Color{ 0, 0, 0, 1 });
        device->Clear(RHI::ClearFlag_Color | RHI::ClearFlag_Depth);
        scene.Render();
    }
    std::array<int, 4> At(Math::Vec3 world) {
        const Math::Vec3 s = cam->WorldToScreen(world);
        const int px = int(s.x), py = kH - 1 - int(s.y);   // экран Y вниз -> readback снизу
        uint8_t p[4] = { 0, 0, 0, 0 };
        device->ReadPixelsRGBA8(px, py, 1, 1, p);
        return { p[0], p[1], p[2], p[3] };
    }
};

// Точки плоскости: у основания куба (снаружи, у грани -x и у грани +z) и далеко.
const Math::Vec3 kNearCubeX { 1.0f - 0.48f, 0.0f, -1.0f };
const Math::Vec3 kNearCubeZ { 1.0f, 0.0f, -1.0f + 0.48f };
const Math::Vec3 kMirrorX   { -1.0f + 0.48f, 0.0f, -1.0f };   // зеркально по x - куба там нет
const Math::Vec3 kFar       { -2.0f, 0.0f, 1.5f };
const Math::Vec3 kCubeTop   { 1.0f, 0.8f, -1.0f };

} // namespace

void RunAmbientOcclusionTests(RHI::IRenderDevice* device) {
    Test::Suite suite("AmbientOcclusion");
    if (!device) return;
    if (!device->IsFeatureSupported(RHI::DeviceFeature::ColorRenderableFloat)) {
        CHECK_MSG(true, "no float render targets - AO is off, skipped");
        return;
    }

    Rig r(device);
    r.Render(false);
    const auto offNear = r.At(kNearCubeX), offFar = r.At(kFar), offTop = r.At(kCubeTop);
    CHECK_MSG(offNear[0] > 200 && offFar[0] > 200, "without AO the plane is evenly lit by the ambient");

    r.Render(true);
    const auto onNearX = r.At(kNearCubeX), onNearZ = r.At(kNearCubeZ), onMirror = r.At(kMirrorX);
    const auto onFar = r.At(kFar), onTop = r.At(kCubeTop);
    std::printf("    AO: near-x %d near-z %d mirror %d far %d top %d (off: near %d far %d top %d)\n",
                onNearX[0], onNearZ[0], onMirror[0], onFar[0], onTop[0], offNear[0], offFar[0], offTop[0]);
    CHECK_MSG(onNearX[0] < offNear[0] - 30, "AO darkens the plane at the cube's -x face");
    CHECK_MSG(onNearZ[0] < offNear[0] - 30, "AO darkens the plane at the cube's +z face");
    CHECK_MSG(std::abs(onMirror[0] - offNear[0]) <= 12, "no darkening at the mirrored spot (AO is not flipped)");
    CHECK_MSG(std::abs(onFar[0] - offFar[0]) <= 8, "open plane far from the cube keeps its ambient");
    CHECK_MSG(std::abs(onTop[0] - offTop[0]) <= 12, "the cube's open top face is not occluded");

    // Полное разрешение (без размытия-повышения) - то же затенение.
    r.aoParams->halfResolution.Override(false);
    r.Render(true);
    CHECK_MSG(r.At(kNearCubeX)[0] < offNear[0] - 30 && std::abs(r.At(kFar)[0] - offFar[0]) <= 8,
              "full resolution: darkens the cube's base, keeps the open plane");
    r.aoParams->halfResolution.Override(true);

    // Выключенный объём - в стеке значения по умолчанию (intensity 0): кадр как
    // без AO (белая текстура по умолчанию).
    r.volume->SetEnabled(false);
    r.Render(true);   // RenderPipeline при IsActive() == false прохода не делает
    CHECK_MSG(r.At(kNearCubeX) == offNear && r.At(kFar) == offFar, "disabled volume leaves the frame unchanged");
    r.volume->SetEnabled(true);

    // Эмиссия не затеняется.
    r.scene.renderSettings.ambientSkyColor = Color::Black();
    r.plane->material = Lit(Color::Black(), Color{ 0.8f, 0.8f, 0.8f, 1.0f });
    r.Render(false);
    const auto emitOff = r.At(kNearCubeX);
    r.Render(true);
    CHECK_MSG(std::abs(r.At(kNearCubeX)[0] - emitOff[0]) <= 1, "emission is not occluded");

    // Прямой свет при directLightingStrength = 0 не затеняется, при 1 - затеняется.
    r.plane->material = Lit(Color::White());
    auto* sun = Light::CreateDirectional(r.scene, Math::Quat::Euler(-90.0f, 0.0f, 0.0f));   // сверху
    (void)sun;
    r.aoParams->directLightingStrength.Override(0.0f);
    r.Render(false);
    const auto sunOff = r.At(kNearCubeX);
    r.Render(true);
    CHECK_MSG(std::abs(r.At(kNearCubeX)[0] - sunOff[0]) <= 1, "directLightingStrength 0: direct light is not occluded");
    r.aoParams->directLightingStrength.Override(1.0f);
    r.Render(true);
    CHECK_MSG(r.At(kNearCubeX)[0] < sunOff[0] - 20, "directLightingStrength 1: direct light is occluded too");
}
