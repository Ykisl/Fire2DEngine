// Блики в объективе на живом устройстве (GL + D3D12):
//   - элемент Glow стоит на проекции источника, вдали от него темно;
//   - источник за преградой (глубина кадра ближе него) - блика нет;
//   - источник далеко за кадром - рендерер кадр не трогает;
//   - LensFlare на spot: бликует, только когда камера в конусе;
//   - 6000 отрисовок с одним набором текстур в кадре: все дошли (D3D12 -
//     таблицы дескрипторов одинакового набора общие, кольцо не кончается).

#include "TestHarness.h"

#include <Fire2D/Graphics/Blit.h>
#include <Fire2D/Graphics/BuiltinShaders.h>
#include <Fire2D/Graphics/GraphicsContext.h>
#include <Fire2D/Graphics/LensFlareData.h>
#include <Fire2D/Graphics/LensFlareRenderer.h>
#include <Fire2D/Graphics/Material.h>
#include <Fire2D/Graphics/Primitives.h>
#include <Fire2D/Graphics/RenderTexture.h>
#include <Fire2D/Math/Quat.h>
#include <Fire2D/RHI/IRenderDevice.h>
#include <Fire2D/Scene/Camera.h>
#include <Fire2D/Scene/GameObject.h>
#include <Fire2D/Scene/LensFlare.h>
#include <Fire2D/Scene/Light.h>
#include <Fire2D/Scene/MeshRenderer.h>
#include <Fire2D/Scene/Scene.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>

using namespace Fire2D;

namespace {

constexpr uint32_t kSize = 64;

std::shared_ptr<Graphics::RenderTexture> Target(RHI::PixelFormat f, bool depth) {
    Graphics::RenderTextureOptions o;
    o.colorFormat    = f;
    o.hasDepth       = depth;
    o.depthAsTexture = depth;
    return Graphics::RenderTexture::Create(kSize, kSize, o);
}

std::array<int, 3> Read(RHI::IRenderDevice* d, const std::shared_ptr<Graphics::Texture>& tex, int x, int y) {
    auto out = Target(RHI::PixelFormat::RGBA8, false);
    Graphics::Blit(tex, *out);
    d->BindRenderTarget(out->Handle());
    uint8_t p[4] = { 0, 0, 0, 0 };
    d->ReadPixelsRGBA8(uint32_t(x), uint32_t(y), 1, 1, p);
    return { p[0], p[1], p[2] };
}

std::shared_ptr<Graphics::LensFlareData> SingleGlow(float stops, int copies = 1) {
    auto d = std::make_shared<Graphics::LensFlareData>();
    Graphics::LensFlareElement e;
    e.shape    = Graphics::LensFlareShape::Glow;
    e.color    = HDRColor(Color::White(), stops);
    e.size     = 0.1f;
    e.softness = 0.0f;
    d->elements.assign(size_t(copies), e);
    return d;
}

} // namespace

void RunLensFlareTests(RHI::IRenderDevice* device) {
    Test::Suite suite("LensFlare");
    if (!device) return;

    Scene scene;
    auto* cam = Camera::CreatePerspective(scene, 60.0f, 0.1f, 100.0f);
    cam->SetViewport(kSize, kSize);
    cam->SetPosition(Math::Vec3{ 0.0f, 0.0f, 0.0f });   // смотрит в -Z
    scene.Update(0.016f);

    auto frame = Target(device->IsFeatureSupported(RHI::DeviceFeature::ColorRenderableFloat)
                        ? RHI::PixelFormat::RGBA16F : RHI::PixelFormat::RGBA8, true);
    CHECK(frame != nullptr);
    if (!frame) return;
    device->BindRenderTarget(frame->Handle());
    device->SetClearColor(Color::Black());
    device->Clear(RHI::ClearFlag_Color | RHI::ClearFlag_Depth);

    Graphics::LensFlareRenderer renderer;
    auto glow = SingleGlow(0.0f);
    Graphics::LensFlareInstance inst;
    inst.data      = glow.get();
    inst.position  = { 0.0f, 0.0f, -5.0f };
    inst.occlusion = true;

    // Глубина пустая (далеко) - источник виден.
    Graphics::SetCameraDepthTexture(frame->DepthAsTexture());
    auto out = renderer.Render(frame->AsTexture(), kSize, kSize, *cam, std::span{ &inst, 1 });
    CHECK(out != nullptr);
    if (out) {
        const auto center = Read(device, out, kSize / 2, kSize / 2);
        const auto corner = Read(device, out, 2, 2);
        CHECK_MSG(center[0] > 200, "the glow sits on the source's projection");
        CHECK_MSG(corner[0] < 5, "far from the source the frame is untouched");
        if (center[0] <= 200) std::printf("      center %d\n", center[0]);
    }

    // Преграда на 2 м перед камерой (между ней и источником) - блика нет.
    {
        auto* wall = scene.Instantiate<GameObject>();
        wall->transform.localPosition = { 0.0f, 0.0f, -2.0f };
        wall->transform.localRotation = Math::Quat::Euler(90.0f, 0.0f, 0.0f);
        auto* mr = wall->AddComponent<MeshRenderer>();
        mr->mesh = Graphics::Primitives::LitPlane({ 10.0f, 10.0f });
        mr->material = std::make_shared<Graphics::Material>(Graphics::BuiltinShaders::SimpleLit());
        mr->material->SetColor("_Tint", Color::Black());   // чёрная: кадр не меняется, только глубина
        scene.Update(0.016f);
        device->BindRenderTarget(frame->Handle());
        device->Clear(RHI::ClearFlag_Color | RHI::ClearFlag_Depth);
        scene.Render();
        // Тёмная стена (без света) поверх чёрного - кадр чёрный, глубина - стена.
        Graphics::SetCameraDepthTexture(frame->DepthAsTexture());
        auto hidden = renderer.Render(frame->AsTexture(), kSize, kSize, *cam, std::span{ &inst, 1 });
        if (hidden) {
            const auto center = Read(device, hidden, kSize / 2, kSize / 2);
            CHECK_MSG(center[0] < 10, "an occluded source has no flare");
        }
        wall->Destroy();
        scene.Update(0.016f);
    }
    Graphics::SetCameraDepthTexture(nullptr);

    // Источник за спиной / далеко за кадром - кадр не трогается.
    inst.position = { 40.0f, 0.0f, -5.0f };
    CHECK_MSG(renderer.Render(frame->AsTexture(), kSize, kSize, *cam, std::span{ &inst, 1 }) == nullptr,
              "a source far outside the frame draws nothing");
    inst.position = { 0.0f, 0.0f, 5.0f };
    CHECK_MSG(renderer.Render(frame->AsTexture(), kSize, kSize, *cam, std::span{ &inst, 1 }) == nullptr,
              "a source behind the camera draws nothing");

    // Spot: блик - только когда камера в конусе.
    {
        auto* go = scene.Instantiate<GameObject>();
        go->transform.localPosition = { 0.0f, 0.0f, -5.0f };
        auto* l = go->AddComponent<Light>();
        l->type      = LightType::Spot;
        l->spotAngle = 30.0f;
        l->innerSpotAngle = 20.0f;
        auto* lf = go->AddComponent<LensFlare>();
        scene.Update(0.016f);
        go->transform.localRotation = Math::Quat::LookRotation({ 0.0f, 0.0f, 1.0f });     // на камеру
        const auto facing = lf->BuildInstance(*cam);
        go->transform.localRotation = Math::Quat::LookRotation({ 1.0f, 0.0f, 0.0f });     // вбок
        const auto away = lf->BuildInstance(*cam);
        CHECK_MSG(facing.has_value() && facing->intensity > 0.9f, "a spot aimed at the camera flares at full strength");
        CHECK_MSG(!away.has_value(), "a spot aimed away does not flare");
    }

    // 6000 отрисовок одним набором текстур (D3D12: кольцо дескрипторов - 4096 таблиц
    // на кадр; одинаковый набор - одна таблица). Элементы - вдоль оси блика от
    // источника до зеркальной точки: последние (после 4096-й отрисовки) лежат в
    // конце оси - если кольцо кончилось, там темно.
    {
        const int copies = 6000;
        auto many = std::make_shared<Graphics::LensFlareData>();
        for (int i = 0; i < copies; ++i) {
            Graphics::LensFlareElement e;
            e.shape    = Graphics::LensFlareShape::Glow;
            e.size     = 0.03f;
            e.softness = 0.0f;
            e.position = 2.0f * float(i) / float(copies - 1);
            many->elements.push_back(e);
        }
        inst.data      = many.get();
        inst.position  = { 0.6f * 5.0f * std::tan(30.0f * 0.017453293f), 0.0f, -5.0f };   // NDC x = 0.6
        inst.occlusion = false;
        device->BindRenderTarget(frame->Handle());
        device->Clear(RHI::ClearFlag_Color | RHI::ClearFlag_Depth);
        auto sum = renderer.Render(frame->AsTexture(), kSize, kSize, *cam, std::span{ &inst, 1 });
        CHECK(sum != nullptr);
        if (sum) {
            const float ndcX = 0.6f * (1.0f - 1.9f);                       // элемент ~5700
            const int x = int((ndcX * 0.5f + 0.5f) * float(kSize));
            const auto tail = Read(device, sum, x, kSize / 2);
            CHECK_MSG(tail[0] > 100, "6000 draws with one texture set all land (the tail of the flare axis is lit)");
            if (tail[0] <= 100) std::printf("      tail %d\n", tail[0]);
        }
    }
    Graphics::SetMainCamera(nullptr);
}
