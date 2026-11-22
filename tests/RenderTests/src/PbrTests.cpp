// Встроенный Lit (PBR, модель LightingPBR) на живом устройстве (GL + D3D12) против
// CPU-эталона формул URP Lit (BRDFData, DirectBRDF, EnvironmentBRDF):
//   - прямой свет: в лоб и под 60 градусов, диэлектрик и металл (карта metallic-roughness);
//   - окружение: металл в ambient не чёрный (отражение), карта occlusion гасит только
//     окружающий свет и по _OcclusionStrength;
//   - карта эмиссии;
//   - карта нормалей (SimpleLit и Lit): +Y - вверх по картинке, наклон по Lambert / GGX,
//     _BumpScale, базис касательных поворачивается с объектом;
//   - Assets::LoadModel: PBR-материалы glTF - Lit, OBJ - SimpleLit; карты цвета - sRGB,
//     карты данных и нормалей - linear, _NORMALMAP + _BumpScale из glTF.
//
// Камера ортографическая, смотрит вдоль -Z: взгляд = +Z в каждом пикселе.

#include "TestHarness.h"

#include <Fire2D/Core/AssetManager.h>
#include <Fire2D/Graphics/BuiltinShaders.h>
#include <Fire2D/Graphics/ColorPipeline.h>
#include <Fire2D/Graphics/Material.h>
#include <Fire2D/Graphics/Model.h>
#include <Fire2D/Graphics/Primitives.h>
#include <Fire2D/Graphics/RenderTexture.h>
#include <Fire2D/Graphics/Texture.h>
#include <Fire2D/Math/Quat.h>
#include <Fire2D/Math/Vec3.h>
#include <Fire2D/RHI/IRenderDevice.h>
#include <Fire2D/Scene/Camera.h>
#include <Fire2D/Scene/GameObject.h>
#include <Fire2D/Scene/Light.h>
#include <Fire2D/Scene/MeshRenderer.h>
#include <Fire2D/Scene/Scene.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>

using namespace Fire2D;

namespace {

constexpr int kSize = 32;

struct Rig {
    RHI::IRenderDevice*                      device = nullptr;
    std::shared_ptr<Graphics::RenderTexture> rt;
    Scene                                    scene;
    MeshRenderer*                            quad = nullptr;

    Rig(RHI::IRenderDevice* d, std::shared_ptr<Graphics::Material> mat) : device(d) {
        rt = Graphics::RenderTexture::CreateForCamera(kSize, kSize);
        auto* cam = scene.Instantiate<GameObject>()->AddComponent<Camera>(2.0f);   // мир [-1,1]
        cam->SetViewport(kSize, kSize);
        cam->SetPosition(Math::Vec3{ 0.0f, 0.0f, 5.0f });
        cam->MakeMain();
        scene.renderSettings.ambientMode     = AmbientMode::Flat;
        scene.renderSettings.ambientSkyColor = Color::Black();
        quad = scene.Instantiate<GameObject>()->AddComponent<MeshRenderer>();
        quad->mesh     = Graphics::Primitives::LitQuad({ 2.0f, 2.0f });   // весь кадр, нормаль +Z
        quad->material = std::move(mat);
    }
    ~Rig() {
        if (device) device->BindRenderTarget(nullptr);
        Graphics::SetMainCamera(nullptr);
    }
    void Render() {
        scene.Update(0.016f);
        device->BindRenderTarget(rt->Handle());
        device->SetClearColor(Color{ 0, 0, 0, 1 });
        device->Clear(RHI::ClearFlag_Color | RHI::ClearFlag_Depth);
        scene.Render();
    }
    std::array<int, 3> Px(int x, int y) {
        uint8_t p[4] = { 0, 0, 0, 0 };
        device->ReadPixelsRGBA8(x, y, 1, 1, p);
        return { p[0], p[1], p[2] };
    }
};

std::shared_ptr<Graphics::Material> LitMaterial(float albedo, float metallic, float smoothness) {
    auto m = std::make_shared<Graphics::Material>(Graphics::BuiltinShaders::Lit());
    m->SetColor("_Tint", Color{ albedo, albedo, albedo, 1.0f });
    m->SetFloat("_Metallic", metallic);
    m->SetFloat("_Smoothness", smoothness);
    return m;
}

// 2x1, левый и правый тексель (linear-данные, ближайший).
std::shared_ptr<Graphics::Texture> TwoTexels(std::array<uint8_t, 4> left, std::array<uint8_t, 4> right) {
    const uint8_t px[8] = { left[0], left[1], left[2], left[3], right[0], right[1], right[2], right[3] };
    Graphics::TextureOptions o;
    o.minFilter = o.magFilter = RHI::TextureFilter::Nearest;
    return Graphics::Texture::FromPixels(px, 2, 1, RHI::PixelFormat::RGBA8, o);
}

// --- CPU-эталон (те же формулы, что инжектит Fire2DShaderc) ---------------------
struct Brdf { float diffuse, specular, roughness, roughness2, grazing, normalization; };

Brdf MakeBrdf(float albedo, float metallic, float smoothness) {
    Brdf b;
    const float oneMinusReflectivity = 0.96f * (1.0f - metallic);
    b.diffuse  = albedo * oneMinusReflectivity;
    b.specular = 0.04f + (albedo - 0.04f) * metallic;
    const float pr = 1.0f - smoothness;
    b.roughness     = std::max(pr * pr, 0.0078125f);
    b.roughness2    = std::max(b.roughness * b.roughness, 6.103515625e-5f);
    b.grazing       = std::clamp(smoothness + 1.0f - oneMinusReflectivity, 0.0f, 1.0f);
    b.normalization = b.roughness * 4.0f + 2.0f;
    return b;
}

float Direct(const Brdf& b, Math::Vec3 n, Math::Vec3 l, Math::Vec3 v) {
    const float ndotl = std::clamp(Math::Dot(n, l), 0.0f, 1.0f);
    const Math::Vec3 h = Math::Normalize(l + v);
    const float noh = std::clamp(Math::Dot(n, h), 0.0f, 1.0f);
    const float loh = std::clamp(Math::Dot(l, h), 0.0f, 1.0f);
    const float d   = noh * noh * (b.roughness2 - 1.0f) + 1.00001f;
    const float spec = std::min(b.roughness2 / ((d * d) * std::max(0.1f, loh * loh) * b.normalization), 100.0f);
    return (b.diffuse + b.specular * spec) * ndotl;
}

// Плоский ambient A, взгляд по нормали: fresnel = 0.
float Indirect(const Brdf& b, float ambient) {
    return ambient * b.diffuse + ambient * b.specular / (b.roughness2 + 1.0f);
}

int ToByte(float v) { return int(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); }
bool Near(int a, int b, int tol = 3) { return std::abs(a - b) <= tol; }

} // namespace

void RunPbrTests(RHI::IRenderDevice* device) {
    Test::Suite suite("Lit (PBR)");
    if (!device || !Graphics::BuiltinShaders::Lit()) { CHECK(false); return; }
    const int c = kSize / 2, left = kSize / 4, right = kSize * 3 / 4;
    const Math::Vec3 n{ 0, 0, 1 }, v{ 0, 0, 1 };

    // ---------- Прямой свет: диэлектрик в лоб и под 60 градусов ----------
    {
        Rig r(device, LitMaterial(0.5f, 0.0f, 0.5f));
        auto* sun = Light::CreateDirectional(r.scene, Math::Quat::Identity());   // светит вдоль -Z
        r.Render();
        const Brdf b = MakeBrdf(0.5f, 0.0f, 0.5f);
        const int head = ToByte(Direct(b, n, { 0, 0, 1 }, v));
        CHECK_MSG(Near(r.Px(c, c)[0], head), ("head-on GGX: expected " + std::to_string(head) +
                                              ", got " + std::to_string(r.Px(c, c)[0])).c_str());

        sun->gameObject->transform.SetRotation(Math::Quat::AngleAxis(60.0f, { 0, 1, 0 }));
        r.Render();
        const Math::Vec3 l = Math::Normalize(Math::Vec3{ std::sin(1.0471976f), 0.0f, std::cos(1.0471976f) });
        const int angled = ToByte(Direct(b, n, l, v));
        CHECK_MSG(Near(r.Px(c, c)[0], angled), ("60 deg GGX: expected " + std::to_string(angled) +
                                                ", got " + std::to_string(r.Px(c, c)[0])).c_str());
    }

    // ---------- Карта metallic-roughness: слева диэлектрик, справа металл ----------
    {
        auto mat = LitMaterial(0.5f, 1.0f, 0.5f);
        mat->SetTexture("_MetallicRoughnessMap", TwoTexels({ 0, 255, 0, 255 }, { 0, 255, 255, 255 }));
        Rig r(device, mat);
        Light::CreateDirectional(r.scene, Math::Quat::Identity());
        r.Render();
        const int dielectric = ToByte(Direct(MakeBrdf(0.5f, 0.0f, 0.5f), n, n, v));
        const int metal      = ToByte(Direct(MakeBrdf(0.5f, 1.0f, 0.5f), n, n, v));
        CHECK_MSG(Near(r.Px(left, c)[0], dielectric), "MR map B = 0: dielectric");
        CHECK_MSG(Near(r.Px(right, c)[0], metal), "MR map B = 1 * _Metallic: metal (no diffuse, F0 = albedo)");

        // G - roughness: G = 0 -> гладкий (smoothness 1), блик в лоб упирается в предел.
        mat->SetTexture("_MetallicRoughnessMap", TwoTexels({ 0, 0, 0, 255 }, { 0, 255, 0, 255 }));
        mat->SetFloat("_Metallic", 0.0f);
        mat->SetColor("_Tint", Color{ 0.1f, 0.1f, 0.1f, 1.0f });
        r.Render();
        const int smooth = ToByte(Direct(MakeBrdf(0.1f, 0.0f, 1.0f), n, n, v));
        const int rough  = ToByte(Direct(MakeBrdf(0.1f, 0.0f, 0.5f), n, n, v));
        CHECK_MSG(Near(r.Px(left, c)[0], smooth) && Near(r.Px(right, c)[0], rough),
                  "MR map G scales roughness (glTF: roughness = factor * G)");
    }

    // ---------- Окружение: металл виден в ambient; occlusion - только окружающий свет ----------
    {
        auto metal = LitMaterial(1.0f, 1.0f, 1.0f);
        Rig r(device, metal);
        r.scene.renderSettings.ambientSkyColor = Color{ 0.5f, 0.5f, 0.5f, 1.0f };
        r.Render();
        const int env = ToByte(Indirect(MakeBrdf(1.0f, 1.0f, 1.0f), 0.5f));
        CHECK_MSG(Near(r.Px(c, c)[0], env), "a smooth metal reflects the ambient (not black like SimpleLit)");

        auto mat = LitMaterial(1.0f, 0.0f, 0.0f);
        mat->SetTexture("_OcclusionMap", TwoTexels({ 255, 0, 0, 255 }, { 0, 0, 0, 255 }));
        r.quad->material = mat;
        r.scene.renderSettings.ambientSkyColor = Color::White();
        r.Render();
        const int open = ToByte(Indirect(MakeBrdf(1.0f, 0.0f, 0.0f), 1.0f));
        CHECK_MSG(Near(r.Px(left, c)[0], open), "occlusion 1: full ambient");
        CHECK_MSG(r.Px(right, c)[0] <= 2, "occlusion 0, strength 1: no ambient");
        mat->SetFloat("_OcclusionStrength", 0.5f);
        r.Render();
        CHECK_MSG(Near(r.Px(right, c)[0], ToByte(0.5f * Indirect(MakeBrdf(1.0f, 0.0f, 0.0f), 1.0f))),
                  "strength 0.5: half of the ambient");

        r.scene.renderSettings.ambientSkyColor = Color::Black();
        Light::CreateDirectional(r.scene, Math::Quat::Identity());
        mat->SetFloat("_OcclusionStrength", 1.0f);
        r.Render();
        CHECK_MSG(Near(r.Px(left, c)[0], r.Px(right, c)[0], 1), "occlusion map does not darken direct light");
    }

    // ---------- Карта эмиссии ----------
    {
        auto mat = LitMaterial(0.0f, 0.0f, 0.5f);
        mat->SetColor("_EmissionColor", Color::White());
        mat->SetTexture("_EmissionMap", TwoTexels({ 0, 0, 0, 255 }, { 255, 128, 0, 255 }));
        Rig r(device, mat);
        r.Render();
        const auto lp = r.Px(left, c), rp = r.Px(right, c);
        CHECK_MSG(lp[0] <= 2 && lp[1] <= 2, "black emission texel - nothing");
        CHECK_MSG(Near(rp[0], 255, 2) && Near(rp[1], 128, 2) && rp[2] <= 2, "emission = _EmissionColor * map");
    }

    // ---------- Карта нормалей (_NORMALMAP): +Y - вверх по картинке, тангент по объекту ----------
    {
        // Слева ровная нормаль, справа наклон на 30 градусов вверх по картинке (glTF / OpenGL).
        const std::array<uint8_t, 4> flatTexel{ 128, 128, 255, 255 }, tiltTexel{ 128, 191, 238, 255 };
        auto unpack = [](std::array<uint8_t, 4> t, float scale, Math::Vec3 tangent, Math::Vec3 bitangent) {
            const float x = (t[0] / 255.0f * 2.0f - 1.0f) * scale, y = (t[1] / 255.0f * 2.0f - 1.0f) * scale;
            return Math::Normalize(tangent * x + bitangent * y + Math::Vec3{ 0, 0, 1 } * (t[2] / 255.0f * 2.0f - 1.0f));
        };
        auto lambert = [](Math::Vec3 nrm, Math::Vec3 l) { return ToByte(std::max(Math::Dot(nrm, l), 0.0f)); };

        auto mat = std::make_shared<Graphics::Material>(Graphics::BuiltinShaders::SimpleLit());
        mat->SetFloat("_Specular", 0.0f);                   // чистый Lambert
        mat->SetTexture("_BumpMap", TwoTexels(flatTexel, tiltTexel));
        mat->EnableKeyword("_NORMALMAP");
        Rig r(device, mat);
        auto* sun = Light::CreateDirectional(r.scene, Math::Quat::AngleAxis(-45.0f, { 1, 0, 0 }));   // свет сверху
        r.Render();
        const Math::Vec3 up = Math::Normalize(Math::Vec3{ 0, 1, 1 }), down = Math::Normalize(Math::Vec3{ 0, -1, 1 });
        const Math::Vec3 tx{ 1, 0, 0 }, by{ 0, 1, 0 };
        auto msg = [&](const char* what, int expect, int got) {
            return std::string(what) + ": expected " + std::to_string(expect) + ", got " + std::to_string(got);
        };
        int e = lambert(unpack(flatTexel, 1, tx, by), up), g = r.Px(left, c)[0];
        CHECK_MSG(Near(g, e), msg("flat texel = vertex normal", e, g).c_str());
        e = lambert(unpack(tiltTexel, 1, tx, by), up); g = r.Px(right, c)[0];
        CHECK_MSG(Near(g, e) && g > r.Px(left, c)[0] + 40,
                  msg("normal tilted up (green), light from above - brighter", e, g).c_str());

        sun->gameObject->transform.SetRotation(Math::Quat::AngleAxis(45.0f, { 1, 0, 0 }));   // свет снизу
        r.Render();
        e = lambert(unpack(tiltTexel, 1, tx, by), down); g = r.Px(right, c)[0];
        CHECK_MSG(Near(g, e) && g + 40 < r.Px(left, c)[0], msg("light from below - darker", e, g).c_str());

        mat->SetFloat("_BumpScale", 0.0f);
        r.Render();
        CHECK_MSG(Near(r.Px(right, c)[0], ToByte(down.z), 1), "_BumpScale 0: the vertex normal");
        mat->SetFloat("_BumpScale", 1.0f);

        // Квад повёрнут на 90 градусов вокруг Z: тангент - +Y, верх картинки - -X.
        r.quad->gameObject->transform.SetRotation(Math::Quat::AngleAxis(90.0f, { 0, 0, 1 }));
        sun->gameObject->transform.SetRotation(Math::Quat::AngleAxis(-45.0f, { 0, 1, 0 }));   // свет слева
        r.Render();
        const Math::Vec3 fromLeft = Math::Normalize(Math::Vec3{ -1, 0, 1 });
        const int px = c, py = kSize * 3 / 4;   // правый тексель карты - теперь сверху кадра
        e = lambert(unpack(tiltTexel, 1, { 0, 1, 0 }, { -1, 0, 0 }), fromLeft); g = r.Px(px, py)[0];
        CHECK_MSG(Near(g, e), msg("rotated object: the tangent basis rotates with it", e, g).c_str());

        // Lit (GGX) - та же карта.
        auto lit = LitMaterial(0.5f, 0.0f, 0.5f);
        lit->SetTexture("_BumpMap", TwoTexels(flatTexel, tiltTexel));
        lit->EnableKeyword("_NORMALMAP");
        r.quad->material = lit;
        r.quad->gameObject->transform.SetRotation(Math::Quat::Identity());
        sun->gameObject->transform.SetRotation(Math::Quat::AngleAxis(-45.0f, { 1, 0, 0 }));
        r.Render();
        e = ToByte(Direct(MakeBrdf(0.5f, 0.0f, 0.5f), unpack(tiltTexel, 1, tx, by), up, v)); g = r.Px(right, c)[0];
        CHECK_MSG(Near(g, e), msg("Lit: normal map in GGX", e, g).c_str());
    }

    // ---------- Assets::LoadModel: шейдер по материалу, цветовое пространство карт ----------
#if defined(FIRE2D_TEST_MESH_OUT)
    {
        const bool wasLinear = Graphics::ColorPipeline::LinearEnabled();
        Graphics::ColorPipeline::SetLinearEnabled(true);   // sRGB-форматы - только в linear-пайплайне
        {
            AssetManager assets;
            auto model = assets.LoadModel(std::string(FIRE2D_TEST_MESH_OUT) + "/PbrMaps.fmesh");
            CHECK(model && model->materials.size() == 2 && model->importedMaterials.size() == 2);
            if (model && model->materials.size() == 2 && model->importedMaterials.size() == 2) {
                const auto lit = Graphics::BuiltinShaders::Lit();
                CHECK_MSG(model->materials[0]->GetShader() == lit.get() && model->materials[1]->GetShader() == lit.get(),
                          "glTF materials get the built-in Lit");
                const IO::ModelMaterial& info = model->importedMaterials[0];
                auto base = model->TextureAt(info.baseColorTexture);
                auto orm  = model->TextureAt(info.metallicRoughnessTexture);
                auto emis = model->TextureAt(info.emissionTexture);
                CHECK(base && orm && emis && model->TextureAt(info.occlusionTexture) == orm);
                if (base && orm && emis) {
                    CHECK_MSG(base->Format() == RHI::PixelFormat::RGBA8_SRGB, "base color map - sRGB");
                    CHECK_MSG(emis->Format() == RHI::PixelFormat::RGBA8_SRGB, "emission map - sRGB");
                    CHECK_MSG(orm->Format()  == RHI::PixelFormat::RGBA8,      "metallic-roughness / occlusion map - linear");
                }
                auto normal = model->TextureAt(info.normalTexture);
                CHECK_MSG(normal && normal->Format() == RHI::PixelFormat::RGBA8, "normal map - linear");
                CHECK_MSG(model->materials[0]->IsKeywordEnabled("_NORMALMAP") &&
                          !model->materials[1]->IsKeywordEnabled("_NORMALMAP"),
                          "_NORMALMAP only on the material with a normal map");
                CHECK_NEAR(model->materials[0]->GetFloat("_BumpScale"), 0.75, 1e-6);
            }
            auto cube = assets.LoadModel(std::string(FIRE2D_TEST_MESH_OUT) + "/Cube_embed.fmesh");
            CHECK(cube && !cube->materials.empty());
            if (cube && !cube->materials.empty())
                CHECK_MSG(cube->materials[0]->GetShader() == Graphics::BuiltinShaders::SimpleLit().get(),
                          "OBJ (Phong) material gets SimpleLit");
        }
        Graphics::ColorPipeline::SetLinearEnabled(wasLinear);
    }
#endif
}
