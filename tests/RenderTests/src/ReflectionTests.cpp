// PlanarReflection на живом устройстве: красный куб над зеркальным полом
// виден в текстуре отражения там, куда его проецирует камера-двойник;
// зелёный куб ПОД полом в отражение не попадает (косая ближняя плоскость);
// Проход двойника - как RenderPipeline::RenderTargetCameras.

#include "TestHarness.h"

#include <Fire2D/Graphics/BuiltinShaders.h>
#include <Fire2D/Graphics/GraphicsContext.h>
#include <Fire2D/Graphics/Material.h>
#include <Fire2D/Graphics/Primitives.h>
#include <Fire2D/Graphics/RenderTexture.h>
#include <Fire2D/Math/Quat.h>
#include <Fire2D/RHI/IRenderDevice.h>
#include <Fire2D/Scene/Camera.h>
#include <Fire2D/Scene/GameObject.h>
#include <Fire2D/Scene/MeshRenderer.h>
#include <Fire2D/Scene/PlanarReflection.h>
#include <Fire2D/Scene/Scene.h>

#include <array>
#include <cstdint>
#include <memory>

using namespace Fire2D;

namespace {

std::shared_ptr<Graphics::Material> Unlit(Color c) {
    auto m = std::make_shared<Graphics::Material>(Graphics::BuiltinShaders::SimpleLit());
    m->SetColor("_Tint", Color::Black());
    m->SetColor("_EmissionColor", c);   // без света - чистый цвет
    return m;
}

MeshRenderer* Cube(Scene& s, Math::Vec3 pos, Color c) {
    auto* go = s.Instantiate<GameObject>();
    go->transform.localPosition = pos;
    auto* mr = go->AddComponent<MeshRenderer>();
    mr->mesh     = Graphics::Primitives::LitCube({ 0.3f, 0.3f, 0.3f });
    mr->material = Unlit(c);
    return mr;
}

} // namespace

void RunReflectionTests(RHI::IRenderDevice* device) {
    Test::Suite suite("PlanarReflection");
    if (!device) return;

    Scene scene;
    scene.renderSettings.ambientMode     = AmbientMode::Flat;
    scene.renderSettings.ambientSkyColor = Color::Black();
    auto* cam = Camera::CreatePerspective(scene, 60.0f, 0.1f, 50.0f);
    cam->SetViewport(64, 64);
    cam->SetPosition(Math::Vec3{ 0.0f, 1.2f, 4.0f }).LookAt({ 0.0f, 0.0f, 0.0f });
    cam->backgroundColor = Color::Black();

    auto* floorGo = scene.Instantiate<GameObject>();
    auto* refl = floorGo->AddComponent<PlanarReflection>();
    refl->resolutionScale = 1.0f;
    refl->hdr          = false;
    refl->blurLevels   = 3;
    refl->depthTexture = true;

    Cube(scene, { 0.0f, 0.8f, 0.0f }, Color::Red());     // над полом
    Cube(scene, { 1.2f, -0.8f, 0.0f }, Color::Green());  // под полом

    scene.Update(0.016f);   // OnStart: двойник + текстура
    scene.Update(0.016f);
    Camera* twin = refl->ReflectionCamera();
    CHECK(twin != nullptr && refl->Texture() != nullptr);
    if (!twin || !refl->Texture()) return;
    CHECK_MSG(twin->targetTexture == refl->Texture(), "twin renders into the reflection texture");

    // Проход двойника.
    auto rt = refl->Texture();
    twin->SetViewport(rt->Width(), rt->Height());
    Graphics::SetMainCamera(cam);
    twin->onPreRender();
    CHECK_MSG(twin->IsMirrored(), "twin view is mirrored");
    Graphics::SetMainCamera(twin);
    device->BindRenderTarget(rt->Handle());
    device->SetClearColor(Color::Black());
    device->Clear(RHI::ClearFlag_Color | RHI::ClearFlag_Depth);
    device->SetInvertCulling(twin->IsMirrored());
    scene.Render();
    device->SetInvertCulling(false);

    auto pixelOf = [&](Math::Vec3 world) {
        const Math::Vec4 c = twin->ViewProjection() * Math::Vec4{ world.x, world.y, world.z, 1.0f };
        const float x = (c.x / c.w * 0.5f + 0.5f) * float(rt->Width());
        const float y = (c.y / c.w * 0.5f + 0.5f) * float(rt->Height());
        uint8_t p[4] = { 0, 0, 0, 0 };
        device->ReadPixelsRGBA8(uint32_t(x), uint32_t(y), 1, 1, p);   // readback - от левого нижнего
        return std::array<int, 3>{ p[0], p[1], p[2] };
    };
    const auto red = pixelOf({ 0.0f, 0.8f, 0.0f });
    CHECK_MSG(red[0] > 150 && red[1] < 60, "the cube above the floor is reflected where the twin projects it");
    const auto below = pixelOf({ 1.2f, -0.8f, 0.0f });
    CHECK_MSG(below[1] < 40, "the cube below the floor is clipped out of the reflection");

    // Глубина двойника - текстурой; пирамида размытия строится после прохода.
    CHECK_MSG(rt->DepthAsTexture() != nullptr, "depthTexture exposes the twin depth");
    twin->onPostRender();
    auto l1 = refl->BlurTexture(1), l3 = refl->BlurTexture(3);
    CHECK(l1 != nullptr && l3 != nullptr && refl->BlurTexture(4) == nullptr);
    if (l1 && l3) {
        CHECK_MSG(l1->Width() == rt->Width() / 2 && l3->Width() == rt->Width() / 8,
                  "each blur level is half the previous one");
        const Math::Vec4 c = twin->ViewProjection() * Math::Vec4{ 0.0f, 0.8f, 0.0f, 1.0f };
        auto levelPixel = [&](Graphics::RenderTexture& level) {
            const float x = (c.x / c.w * 0.5f + 0.5f) * float(level.Width());
            const float y = (c.y / c.w * 0.5f + 0.5f) * float(level.Height());
            device->BindRenderTarget(level.Handle());
            uint8_t p[4] = { 0, 0, 0, 0 };
            device->ReadPixelsRGBA8(uint32_t(x), uint32_t(y), 1, 1, p);
            return std::array<int, 3>{ p[0], p[1], p[2] };
        };
        const auto b1 = levelPixel(*l1);
        const auto b3 = levelPixel(*l3);
        CHECK_MSG(b1[0] > 100 && b1[1] < 60, "blur level 1 keeps the reflected cube");
        CHECK_MSG(b3[0] > 10 && b3[0] < red[0], "blur level 3 spreads it (dimmer, still red)");
    }

    device->BindRenderTarget(nullptr);
    Graphics::SetMainCamera(nullptr);
}
