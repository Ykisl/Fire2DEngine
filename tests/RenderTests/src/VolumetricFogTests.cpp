// Объёмный туман на живом устройстве (GL + D3D12): override VolumetricFog
// глобального объёма -> стек камеры -> VolumetricFogRenderer эффектом движка в
// PostProcessStack::Execute (как в RenderPipeline):
//   - однородный туман без света источников: пиксель = E * T + A * (1 - T),
//     T = exp(-density * d) (интегрирование точное для постоянной плотности -
//     ответ не зависит от числа шагов и сдвига начала луча);
//   - spot-свет поперёк взгляда: луч в тумане светлее, чем небо вне луча.
// Сцена рисуется в RGBA16F-RT с глубиной-текстурой (она же _CameraDepthTexture),
// туман - через PostProcessStack::Execute, результат копируется в RGBA8.

#include "TestHarness.h"

#include <Fire2D/Graphics/Blit.h>
#include <Fire2D/Graphics/BuiltinShaders.h>
#include <Fire2D/Graphics/ColorPipeline.h>
#include <Fire2D/Graphics/GraphicsContext.h>
#include <Fire2D/Graphics/Material.h>
#include <Fire2D/Graphics/PostProcess/PostProcessStack.h>
#include <Fire2D/Graphics/PostProcess/VolumetricFog.h>
#include <Fire2D/Graphics/PostProcess/VolumetricFogRenderer.h>
#include <Fire2D/Graphics/Primitives.h>
#include <Fire2D/Graphics/RenderTexture.h>
#include <Fire2D/Math/Quat.h>
#include <Fire2D/RHI/IRenderDevice.h>
#include <Fire2D/Scene/Camera.h>
#include <Fire2D/Scene/GameObject.h>
#include <Fire2D/Scene/Light.h>
#include <Fire2D/Scene/MeshRenderer.h>
#include <Fire2D/Scene/Scene.h>
#include <Fire2D/Scene/Volume.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>

using namespace Fire2D;

namespace {

constexpr uint32_t kSize = 32;

// Стена перед камерой на расстоянии dist: светится цветом emission, без освещения.
void Wall(Scene& s, float dist, Color emission) {
    auto* go = s.Instantiate<GameObject>();
    go->transform.localPosition = { 0.0f, 0.0f, -dist };
    go->transform.localRotation = Math::Quat::Euler(90.0f, 0.0f, 0.0f);   // плоскость XZ -> лицом к +Z
    auto* mr = go->AddComponent<MeshRenderer>();
    mr->mesh = Graphics::Primitives::LitPlane({ 200.0f, 200.0f });
    auto m = std::make_shared<Graphics::Material>(Graphics::BuiltinShaders::SimpleLit());
    m->SetColor("_Tint", Color::Black());
    m->SetColor("_EmissionColor", emission);
    mr->material = m;
    mr->shadowCastingMode = ShadowCastingMode::Off;
}

// Сцена -> RT с глубиной, туман -> RGBA8; вернуть пиксель (линейный 0..255).
std::array<int, 3> RenderFogged(RHI::IRenderDevice* device, Scene& scene, Camera& cam,
                                Graphics::VolumetricFogRenderer& fog, int px, int py) {
    Graphics::RenderTextureOptions o;
    o.colorFormat    = RHI::PixelFormat::RGBA16F;
    o.hasDepth       = true;
    o.depthAsTexture = true;
    auto rt  = Graphics::RenderTexture::Create(kSize, kSize, o);
    Graphics::RenderTextureOptions oo;
    oo.colorFormat = RHI::PixelFormat::RGBA8;
    auto out = Graphics::RenderTexture::Create(kSize, kSize, oo);
    if (!rt || !out) return { -1, -1, -1 };

    device->BindRenderTarget(rt->Handle());
    device->SetClearColor(Color::Black());
    device->Clear(RHI::ClearFlag_Color | RHI::ClearFlag_Depth);
    scene.Render();
    Graphics::SetCameraDepthTexture(rt->DepthAsTexture());

    scene.VolumeMgr().Evaluate(cam.volumeStack, cam.Position(), cam.volumeLayerMask);
    Graphics::PostProcessStack stack;
    Graphics::PostEffect* builtins[] = { &fog };
    const Graphics::PostProcessResult r = stack.Execute(rt->AsTexture(), kSize, kSize, RHI::PixelFormat::RGBA16F,
                                                        true, cam.volumeStack, nullptr, builtins);
    Graphics::Blit(r.texture, *out);
    device->BindRenderTarget(out->Handle());
    uint8_t p[4] = { 0, 0, 0, 0 };
    device->ReadPixelsRGBA8(uint32_t(px), uint32_t(py), 1, 1, p);
    Graphics::SetCameraDepthTexture(nullptr);
    return { p[0], p[1], p[2] };
}

} // namespace

void RunVolumetricFogTests(RHI::IRenderDevice* device) {
    Test::Suite suite("VolumetricFog");
    if (!device) return;
    if (!device->IsFeatureSupported(RHI::DeviceFeature::ColorRenderableFloat)) {
        CHECK_MSG(true, "no float render targets - fog checks skipped");
        return;
    }

    // ---------- Однородный туман: точная формула ----------
    const Color emission{ 0.8f, 0.2f, 0.1f, 1.0f };
    const Color ambient{ 0.1f, 0.3f, 0.6f, 1.0f };
    for (float dist : { 3.0f, 12.0f }) {
        Scene scene;
        scene.renderSettings.ambientMode     = AmbientMode::Flat;
        scene.renderSettings.ambientSkyColor = ambient;
        auto* cam = Camera::CreatePerspective(scene, 60.0f, 0.1f, 100.0f);
        cam->SetViewport(kSize, kSize);
        cam->SetPosition(Math::Vec3{ 0.0f, 0.0f, 0.0f });
        Wall(scene, dist, emission);
        scene.Update(0.016f);

        auto& f = Volume::CreateGlobal(scene)->profile->Add<Graphics::VolumetricFog>();
        f.enabled.Override(true);
        f.density.Override(0.1f);
        f.globalDensity.Override(0.0f);
        f.baseHeight.Override(50.0f);      // вся сцена ниже слоя - плотность постоянна
        f.heightNoise.Override(0.0f);
        f.noiseIntensity.Override(0.0f);
        f.sceneScatter.Override(0.0f);
        f.ambientIntensity.Override(1.0f);
        f.resolutionScale.Override(1.0f);
        Graphics::VolumetricFogRenderer fog;
        const auto px = RenderFogged(device, scene, *cam, fog, kSize / 2, kSize / 2);
        const float T = std::exp(-0.1f * dist);
        const Color E = Graphics::ColorPipeline::ToRender(emission);
        const Color A = Graphics::ColorPipeline::ToRender(ambient);
        const int want[3] = { int(std::lround(std::clamp(E.r * T + A.r * (1.0f - T), 0.0f, 1.0f) * 255.0f)),
                              int(std::lround(std::clamp(E.g * T + A.g * (1.0f - T), 0.0f, 1.0f) * 255.0f)),
                              int(std::lround(std::clamp(E.b * T + A.b * (1.0f - T), 0.0f, 1.0f) * 255.0f)) };
        const bool ok = std::abs(px[0] - want[0]) <= 3 && std::abs(px[1] - want[1]) <= 3 && std::abs(px[2] - want[2]) <= 3;
        CHECK_MSG(ok, dist < 5.0f ? "uniform fog at 3 m: E*T + A*(1-T)" : "uniform fog at 12 m: E*T + A*(1-T)");
        if (!ok) std::printf("      got %d %d %d, want %d %d %d\n", px[0], px[1], px[2], want[0], want[1], want[2]);
        if (dist < 5.0f) {
            f.enabled.Override(false);
            scene.VolumeMgr().Evaluate(cam->volumeStack, cam->Position(), cam->volumeLayerMask);
            CHECK_MSG(!fog.IsActive(cam->volumeStack), "fog override disabled - the renderer is inactive");
        }
        fog.Invalidate();
        Graphics::SetMainCamera(nullptr);
    }

    // ---------- Луч прожектора в тумане ----------
    {
        Scene scene;
        scene.renderSettings.ambientMode     = AmbientMode::Flat;
        scene.renderSettings.ambientSkyColor = Color::Black();
        auto* cam = Camera::CreatePerspective(scene, 60.0f, 0.1f, 100.0f);
        cam->SetViewport(kSize, kSize);
        cam->SetPosition(Math::Vec3{ 0.0f, 0.0f, 0.0f });
        Wall(scene, 30.0f, Color::Black());
        // Spot слева, светит вправо поперёк взгляда на глубине 10 м.
        auto* go = scene.Instantiate<GameObject>();
        go->transform.localPosition = { -6.0f, 0.0f, -10.0f };
        go->transform.localRotation = Math::Quat::LookRotation({ 1.0f, 0.0f, 0.0f });
        auto* l = go->AddComponent<Light>();
        l->type      = LightType::Spot;
        l->range     = 20.0f;
        l->spotAngle = 20.0f;
        l->innerSpotAngle = 10.0f;
        l->intensity = 300.0f;
        scene.Update(0.016f);

        auto& f = Volume::CreateGlobal(scene)->profile->Add<Graphics::VolumetricFog>();
        f.enabled.Override(true);
        f.density.Override(0.05f);
        f.globalDensity.Override(0.0f);
        f.baseHeight.Override(50.0f);
        f.heightNoise.Override(0.0f);
        f.noiseIntensity.Override(0.0f);
        f.sceneScatter.Override(0.0f);
        f.ambientIntensity.Override(0.0f);
        f.resolutionScale.Override(1.0f);
        f.steps.Override(96);
        Graphics::VolumetricFogRenderer fog;
        const auto beam = RenderFogged(device, scene, *cam, fog, kSize / 2, kSize / 2);
        const auto sky  = RenderFogged(device, scene, *cam, fog, kSize / 2, kSize - 2);
        CHECK_MSG(beam[0] > sky[0] + 20, "a spot light lights its cone in the fog");
        CHECK_MSG(sky[0] < 25, "outside the cone the fog stays dark");
        if (beam[0] <= sky[0] + 20) std::printf("      beam %d, outside %d\n", beam[0], sky[0]);
        l->volumetricIntensity = 0.0f;
        scene.Update(0.016f);
        const auto dimmed = RenderFogged(device, scene, *cam, fog, kSize / 2, kSize / 2);
        CHECK_MSG(dimmed[0] < beam[0] / 4 + 3, "volumetricIntensity = 0 removes the light from the fog");
        fog.Invalidate();
        Graphics::SetMainCamera(nullptr);
    }
}
