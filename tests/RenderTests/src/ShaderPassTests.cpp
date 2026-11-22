// Свои pass'ы шейдера на живом устройстве (GL + D3D12), фикстура CustomPasses.shader:
//   - Forward через FragmentLit + #pragma lighting Flat: пиксель = половина цвета
//     источника (ambient чёрный); pass'ы ShadowCaster / DepthNormals в обычной
//     отрисовке не рисуются;
//   - свой ShadowCaster: тень от него (NO_SHADOW - keyword только этого pass'а -
//     тени нет, встроенный отбрасыватель её бы дал);
//   - свой DepthNormals: экранный AO от объекта (NO_DEPTH_NORMALS - объекта в
//     проходе нет, затенения у его основания нет);
//   - неизвестный LightMode в данных - Shader::Create отказывает.

#include "TestHarness.h"

#include <Fire2D/Graphics/AmbientOcclusionRenderer.h>
#include <Fire2D/Graphics/BuiltinShaders.h>
#include <Fire2D/Graphics/GraphicsContext.h>
#include <Fire2D/Graphics/Material.h>
#include <Fire2D/Graphics/Primitives.h>
#include <Fire2D/Graphics/RenderTexture.h>
#include <Fire2D/Graphics/Shader.h>
#include <Fire2D/Graphics/ShadowMap.h>
#include <Fire2D/IO/Shader/ShaderSerialization.h>
#include <Fire2D/Math/Quat.h>
#include <Fire2D/Render/DepthNormalsPass.h>
#include <Fire2D/Render/ShadowPass.h>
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

namespace Fire2D::Shading {
extern const std::uint8_t kShader_CustomPasses[];
extern const std::size_t  kShader_CustomPasses_Size;
}

using namespace Fire2D;

namespace {

std::shared_ptr<Graphics::Shader> LoadCustomPasses() {
    IO::ShaderData data;
    if (!IO::ReadShaderData(Shading::kShader_CustomPasses, Shading::kShader_CustomPasses_Size, data)) return nullptr;
    return Graphics::Shader::Create(data);
}

std::shared_ptr<Graphics::Material> Lit(Color tint) {
    auto m = std::make_shared<Graphics::Material>(Graphics::BuiltinShaders::SimpleLit());
    m->SetColor("_Tint", tint);
    m->SetFloat("_Specular", 0.0f);
    return m;
}

std::array<int, 4> Read(RHI::IRenderDevice* device, const Camera& cam, Math::Vec3 world, int height) {
    const Math::Vec3 s = cam.WorldToScreen(world);
    const int px = int(s.x), py = height - 1 - int(s.y);   // экран Y вниз -> readback снизу
    uint8_t p[4] = { 0, 0, 0, 0 };
    device->ReadPixelsRGBA8(px, py, 1, 1, p);
    return { p[0], p[1], p[2], p[3] };
}

// Ортокамера сверху, солнце под 45 градусов вдоль +X: тень куба - на x = +1.
struct ShadowRig {
    static constexpr int kSize = 64;
    RHI::IRenderDevice*                      device = nullptr;
    std::shared_ptr<Graphics::RenderTexture> rt;
    Scene                                    scene;
    Render::ShadowPass                       pass;
    Camera*                                  cam  = nullptr;
    MeshRenderer*                            cube = nullptr;

    ShadowRig(RHI::IRenderDevice* d, std::shared_ptr<Graphics::Material> cubeMaterial) : device(d) {
        rt  = Graphics::RenderTexture::CreateForCamera(kSize, kSize);
        cam = scene.Instantiate<GameObject>()->AddComponent<Camera>(4.0f);
        cam->SetViewport(kSize, kSize);
        cam->SetPosition(Math::Vec3{ 0.0f, 5.0f, 0.0f });
        cam->SetRotation(Math::Quat::Euler(-90.0f, 0.0f, 0.0f));
        cam->MakeMain();
        scene.renderSettings.ambientMode      = AmbientMode::Flat;
        scene.renderSettings.ambientSkyColor  = Color::Black();
        scene.renderSettings.shadowDistance   = 20.0f;
        scene.renderSettings.shadowCascades   = 1;
        scene.renderSettings.shadowResolution = 512;

        auto* plane = scene.Instantiate<GameObject>()->AddComponent<MeshRenderer>();
        plane->mesh     = Graphics::Primitives::LitPlane({ 4.0f, 4.0f }, Color::White());
        plane->material = Lit(Color::White());

        auto* cubeGo = scene.Instantiate<GameObject>();
        cubeGo->transform.localPosition = { 0.0f, 1.0f, 0.0f };
        cube = cubeGo->AddComponent<MeshRenderer>();
        cube->mesh     = Graphics::Primitives::LitCube({ 0.25f, 0.25f, 0.25f }, Color::White());
        cube->material = std::move(cubeMaterial);

        Light::CreateDirectional(scene, Math::Quat::LookRotation(Math::Normalize(Math::Vec3{ 1.0f, -1.0f, 0.0f })))
            ->shadows = LightShadows::Hard;
    }
    ~ShadowRig() {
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
    std::array<int, 4> At(Math::Vec3 world) { return Read(device, *cam, world, kSize); }
};

// Как RenderTests AmbientOcclusion: белая плоскость, куб на ней, ровный белый
// ambient, перспективная камера, AO глобального объёма.
struct AoRig {
    static constexpr int kW = 160, kH = 120;
    RHI::IRenderDevice*                      device = nullptr;
    std::shared_ptr<Graphics::RenderTexture> rt;
    Scene                                    scene;
    Render::DepthNormalsPass                 prepass;
    Graphics::AmbientOcclusionRenderer       ao;
    Camera*                                  cam = nullptr;

    AoRig(RHI::IRenderDevice* d, std::shared_ptr<Graphics::Material> cubeMaterial) : device(d) {
        rt  = Graphics::RenderTexture::CreateForCamera(kW, kH);
        cam = Camera::CreatePerspective(scene, 60.0f, 0.1f, 50.0f);
        cam->SetViewport(kW, kH);
        cam->SetPosition(Math::Vec3{ 0.0f, 6.0f, 4.0f }).LookAt({ 0.0f, 0.0f, -0.5f });
        auto& params = Volume::CreateGlobal(scene)->profile->Add<Graphics::AmbientOcclusion>();
        params.intensity.Override(1.5f);
        params.radius.Override(0.8f);
        scene.renderSettings.ambientMode      = AmbientMode::Flat;
        scene.renderSettings.ambientSkyColor  = Color::White();
        scene.renderSettings.ambientIntensity = 1.0f;

        auto* plane = scene.Instantiate<GameObject>()->AddComponent<MeshRenderer>();
        plane->mesh     = Graphics::Primitives::LitPlane({ 6.0f, 6.0f }, Color::White());
        plane->material = Lit(Color::White());

        auto* cubeGo = scene.Instantiate<GameObject>();
        cubeGo->transform.localPosition = { 1.0f, 0.4f, -1.0f };
        auto* cube = cubeGo->AddComponent<MeshRenderer>();
        cube->mesh     = Graphics::Primitives::LitCube({ 0.4f, 0.4f, 0.4f }, Color::White());
        cube->material = std::move(cubeMaterial);
    }
    ~AoRig() {
        prepass.Invalidate();
        ao.Invalidate();
        Graphics::SetGlobalTexture(Graphics::kAmbientOcclusionTextureName, nullptr);
        if (device) device->BindRenderTarget(nullptr);
        Graphics::SetMainCamera(nullptr);
    }
    void Render(bool withAo) {
        scene.Update(0.016f);
        Graphics::EnsureShadowMapBound();
        Graphics::SetGlobalTexture(Graphics::kAmbientOcclusionTextureName, nullptr);
        scene.VolumeMgr().Evaluate(cam->volumeStack, cam->Position(), cam->volumeLayerMask);
        const auto& settings = cam->volumeStack.Get<Graphics::AmbientOcclusion>();
        if (withAo && prepass.Render(scene, *cam, kW, kH))
            Graphics::SetGlobalTexture(Graphics::kAmbientOcclusionTextureName,
                                       ao.Render(prepass.Normals(), prepass.Depth(), kW, kH, settings, *cam));
        device->BindRenderTarget(rt->Handle());
        device->SetClearColor(Color{ 0, 0, 0, 1 });
        device->Clear(RHI::ClearFlag_Color | RHI::ClearFlag_Depth);
        scene.Render();
    }
    std::array<int, 4> At(Math::Vec3 world) { return Read(device, *cam, world, kH); }
};

bool Bright(const std::array<int, 4>& p) { return p[0] > 120 && p[1] > 120; }
bool Dark(const std::array<int, 4>& p)   { return p[0] < 25 && p[1] < 25; }

} // namespace

void RunShaderPassTests(RHI::IRenderDevice* device) {
    Test::Suite suite("ShaderPasses");
    if (!device) return;

    auto shader = LoadCustomPasses();
    CHECK_MSG(shader != nullptr, "CustomPasses shader loads");
    if (!shader) return;
    CHECK(shader->PassCount() == 3);
    CHECK(shader->IsForwardPass(0) && !shader->IsForwardPass(1) && !shader->IsForwardPass(2));
    CHECK(shader->FindPass(Graphics::ShaderLightMode::ShadowCaster) == 1);
    CHECK(shader->FindPass(Graphics::ShaderLightMode::DepthNormals) == 2);
    CHECK_MSG(shader->KeywordBit("NO_SHADOW") != 0 && shader->KeywordBit("NO_DEPTH_NORMALS") != 0,
              "keywords of all passes are known to the shader");

    // ---------- Forward (своя модель) + свой ShadowCaster ----------
    {
        auto mat = std::make_shared<Graphics::Material>(shader);
        ShadowRig r(device, mat);
        r.Render();
        const auto top = r.At(Math::Vec3{ 0.0f, 1.25f, 0.0f });
        std::printf("    cube top (Flat lighting) %d %d %d\n", top[0], top[1], top[2]);
        CHECK_MSG(std::abs(top[0] - 128) <= 3 && std::abs(top[1] - 128) <= 3 && std::abs(top[2] - 128) <= 3,
                  "FragmentLit with #pragma lighting Flat: half the light, no other pass drawn over it");
        CHECK_MSG(Dark(r.At(Math::Vec3{ 1.0f, 0.0f, 0.0f })), "the shader's own ShadowCaster casts the shadow");
        CHECK(Bright(r.At(Math::Vec3{ -1.0f, 0.0f, 0.0f })));

        mat->EnableKeyword("NO_SHADOW");
        r.Render();
        CHECK_MSG(Bright(r.At(Math::Vec3{ 1.0f, 0.0f, 0.0f })),
                  "NO_SHADOW (a keyword of the ShadowCaster pass only) - no shadow: the own pass is used");
        const auto topAgain = r.At(Math::Vec3{ 0.0f, 1.25f, 0.0f });
        CHECK_MSG(std::abs(topAgain[0] - top[0]) <= 1, "the shadow-pass keyword does not change the forward pass");
    }

    // ---------- Свой DepthNormals -> экранный AO ----------
    if (device->IsFeatureSupported(RHI::DeviceFeature::ColorRenderableFloat)) {
        const Math::Vec3 nearCube{ 1.0f - 0.48f, 0.0f, -1.0f };
        auto mat = std::make_shared<Graphics::Material>(shader);
        AoRig r(device, mat);
        r.Render(false);
        const auto off = r.At(nearCube);
        r.Render(true);
        const auto on = r.At(nearCube);
        mat->EnableKeyword("NO_DEPTH_NORMALS");
        r.Render(true);
        const auto hidden = r.At(nearCube);
        std::printf("    AO at the cube's base: off %d, own DepthNormals %d, NO_DEPTH_NORMALS %d\n",
                    off[0], on[0], hidden[0]);
        CHECK_MSG(on[0] < off[0] - 30, "the shader's own DepthNormals pass puts the cube into AO");
        CHECK_MSG(std::abs(hidden[0] - off[0]) <= 12, "NO_DEPTH_NORMALS: the cube is not in the pass - no AO");
    }

    // ---------- Неизвестный LightMode ----------
    {
        IO::ShaderData data;
        CHECK(IO::ReadShaderData(Shading::kShader_CustomPasses, Shading::kShader_CustomPasses_Size, data));
        data.subShaders[0].passes[1].tags = { { "LightMode", "Bogus" } };
        CHECK_MSG(Graphics::Shader::Create(data) == nullptr, "unknown LightMode - Shader::Create refuses");
    }
}
