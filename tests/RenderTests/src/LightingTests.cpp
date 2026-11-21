// Освещение и импортированные модели на реальном GL: SimpleLit + Light +
// RenderSettings через Scene::Render, instancing-вариант, нормали при
// неравномерном масштабе, нормированный Blinn-Phong, .fmesh с текстурой
// (встроенной и по ссылке) - ориентация UV до пикселя.
//
// Камера ортографическая, смотрит вдоль -Z: точная экспектация без
// перспективы (направление взгляда = +Z для любого пикселя).

#include "TestHarness.h"

#include <Fire2D/Core/AssetManager.h>
#include <Fire2D/Graphics/BuiltinShaders.h>
#include <Fire2D/Graphics/GraphicsContext.h>
#include <Fire2D/Graphics/LightConstants.h>
#include <Fire2D/Graphics/Material.h>
#include <Fire2D/Graphics/Mesh.h>
#include <Fire2D/Graphics/Model.h>
#include <Fire2D/Graphics/Primitives.h>
#include <Fire2D/Graphics/RenderTexture.h>
#include <Fire2D/Graphics/VertexLit.h>
#include <Fire2D/Math/Mat4.h>
#include <Fire2D/Math/Quat.h>
#include <Fire2D/RHI/IRenderDevice.h>
#include <Fire2D/Scene/Camera.h>
#include <Fire2D/Scene/GameObject.h>
#include <Fire2D/Scene/Light.h>
#include <Fire2D/Scene/MeshRenderer.h>
#include <Fire2D/Scene/Scene.h>

#include <array>
#include <cstdint>
#include <cstdlib>
#include <string>

using namespace Fire2D;

namespace {

constexpr int kSize = 64;

struct Rig {
    RHI::IRenderDevice*                    device = nullptr;
    std::shared_ptr<Graphics::RenderTexture> rt;
    Scene                                  scene;
    Camera*                                cam = nullptr;

    explicit Rig(RHI::IRenderDevice* d) : device(d) {
        rt  = Graphics::RenderTexture::CreateForCamera(kSize, kSize);
        cam = scene.Instantiate<GameObject>()->AddComponent<Camera>(2.0f);   // мир [-1,1]
        cam->SetViewport(kSize, kSize);
        cam->SetPosition(Math::Vec3{ 0.0f, 0.0f, 5.0f });
        cam->MakeMain();
        // Без ambient - в пикселе только то, что даёт тестируемый свет.
        scene.renderSettings.ambientMode     = AmbientMode::Flat;
        scene.renderSettings.ambientSkyColor = Color::Black();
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
    std::array<int, 4> Px(int x, int y) {
        uint8_t p[4] = { 0, 0, 0, 0 };
        device->ReadPixelsRGBA8(x, y, 1, 1, p);
        return { p[0], p[1], p[2], p[3] };
    }
};

std::shared_ptr<Graphics::Material> LitMaterial(Color tint, float specular = 0.0f, float smoothness = 0.5f) {
    auto m = std::make_shared<Graphics::Material>(Graphics::BuiltinShaders::SimpleLit());
    m->SetColor("_Tint", tint);
    m->SetFloat("_Specular", specular);
    m->SetFloat("_Smoothness", smoothness);
    return m;
}

// Плита 1.8 x 1.8 лицом к камере (+Z), передняя грань на z = 0.1.
MeshRenderer* AddSlab(Scene& scene, std::shared_ptr<Graphics::Material> mat) {
    auto* mr = scene.Instantiate<GameObject>()->AddComponent<MeshRenderer>();
    mr->mesh     = Graphics::Primitives::LitCube({ 0.9f, 0.9f, 0.1f });
    mr->material = std::move(mat);
    return mr;
}

bool Near(int a, int b, int tol) { return std::abs(a - b) <= tol; }

} // namespace

void RunLightingTests(RHI::IRenderDevice* device) {
    using namespace Fire2D::Graphics;
    Test::Suite suite("Lighting");
    const int c = kSize / 2;

    // ---------- Directional Lambert: NdotL = 1 и 0.5 ----------
    {
        Rig r(device);
        if (!r.rt) { CHECK(false); return; }
        AddSlab(r.scene, LitMaterial(Color::White()));
        auto* sun = Light::CreateDirectional(r.scene, Math::Quat::Identity());   // светит вдоль -Z
        r.Render();
        auto p = r.Px(c, c);
        CHECK_MSG(p[0] >= 250 && p[1] >= 250 && p[2] >= 250, "white albedo, head-on directional -> 1.0");

        sun->gameObject->transform.SetRotation(Math::Quat::AngleAxis(60.0f, { 0, 1, 0 }));
        r.Render();
        p = r.Px(c, c);
        CHECK_MSG(Near(p[0], 128, 3), "directional at 60 deg -> NdotL 0.5");

        sun->intensity = 0.0f;   // выключен яркостью -> только ambient (чёрный)
        r.Render();
        CHECK_MSG(r.Px(c, c)[0] <= 2, "no light + black ambient -> black");
        // Фон за плитой не тронут (меш реально ограничен, не fullscreen).
        CHECK(r.Px(1, 1)[0] == 0);
    }

    // ---------- Ambient Flat: albedo * ambient ----------
    {
        Rig r(device);
        if (!r.rt) return;
        AddSlab(r.scene, LitMaterial(Color::White()));
        r.scene.renderSettings.ambientSkyColor = Color{ 0.25f, 0.5f, 0.75f, 1.0f };
        r.Render();
        auto p = r.Px(c, c);
        CHECK_MSG(Near(p[0], 64, 2) && Near(p[1], 128, 2) && Near(p[2], 191, 2), "flat ambient tint");

        // Трилайт: грань смотрит на горизонт (n.y = 0) -> цвет экватора.
        r.scene.renderSettings.ambientMode         = AmbientMode::Trilight;
        r.scene.renderSettings.ambientEquatorColor = Color{ 0.0f, 1.0f, 0.0f, 1.0f };
        r.Render();
        p = r.Px(c, c);
        CHECK_MSG(p[0] < 4 && p[1] > 250, "trilight: horizontal normal -> equator color");
    }

    // ---------- Point light: 1/d^2 ----------
    {
        Rig r(device);
        if (!r.rt) return;
        AddSlab(r.scene, LitMaterial(Color::White()));
        Light::CreatePoint(r.scene, { 0.0f, 0.0f, 2.1f }, 100.0f, Color::White(), 2.0f);   // d = 2
        r.Render();
        CHECK_MSG(Near(r.Px(c, c)[0], 128, 3), "point light: intensity 2 at distance 2 -> 0.5");
        // Дальше от центра - темнее (и угол, и расстояние).
        CHECK_MSG(r.Px(c + 25, c)[0] < r.Px(c, c)[0], "point light falls off away from center");
    }

    // ---------- Spot: вне конуса - тень ----------
    {
        Rig r(device);
        if (!r.rt) return;
        AddSlab(r.scene, LitMaterial(Color::White()));
        Light* spot = Light::CreatePoint(r.scene, { 0.0f, 0.0f, 2.1f }, 100.0f, Color::White(), 4.0f);
        spot->type = LightType::Spot;
        spot->spotAngle = 20.0f;          // конус радиусом ~0.37 на плите
        spot->innerSpotAngle = 10.0f;
        r.Render();
        CHECK_MSG(r.Px(c, c)[0] > 200, "spot lights its axis");
        CHECK_MSG(r.Px(c + 24, c)[0] < 3, "spot is dark outside the cone");
    }

    // ---------- Нормаль при неравномерном масштабе ----------
    {
        // Квад в плоскости x = -z: нормаль (1,0,1)/sqrt2. Масштаб X=2 ->
        // правильная мировая нормаль ~ S^-1 n = (0.447, 0, 0.894) -> NdotL(+Z) =
        // 0.894; наивное M*n дало бы 0.447.
        Rig r(device);
        if (!r.rt) return;
        const Math::Vec3 n = Math::Normalize(Math::Vec3{ 1, 0, 1 });
        std::array<VertexLit, 4> v{ {
            { { -0.4f, -0.8f,  0.4f }, n, { 0, 1 } },
            { {  0.4f, -0.8f, -0.4f }, n, { 1, 1 } },
            { {  0.4f,  0.8f, -0.4f }, n, { 1, 0 } },
            { { -0.4f,  0.8f,  0.4f }, n, { 0, 0 } },
        } };
        std::array<uint16_t, 6> idx{ 0, 1, 2, 0, 2, 3 };
        auto* mr = r.scene.Instantiate<GameObject>()->AddComponent<MeshRenderer>();
        mr->mesh = std::shared_ptr<Mesh>(Mesh::CreateIndexed(std::span{ v }, std::span{ idx }).release());
        mr->material = LitMaterial(Color::White());
        mr->gameObject->transform.localScale = { 2.0f, 1.0f, 1.0f };
        Light::CreateDirectional(r.scene, Math::Quat::Identity());
        r.Render();
        CHECK_MSG(Near(r.Px(c, c)[0], 228, 4), "non-uniform scale: inverse-transpose normal (0.894)");
    }

    // ---------- Нормированный Blinn-Phong ----------
    {
        // Чёрный albedo: в пикселе только блик. F0 = 0.08 * 0.5 = 0.04,
        // n = exp2(10*0.5+1) = 64, NdotH = NdotL = 1 ->
        // 0.04 * (64+8)/(8pi) = 0.1146 -> 29.
        Rig r(device);
        if (!r.rt) return;
        AddSlab(r.scene, LitMaterial(Color::Black(), 0.5f, 0.5f));
        Light::CreateDirectional(r.scene, Math::Quat::Identity());
        r.Render();
        CHECK_MSG(Near(r.Px(c, c)[0], 29, 3), "normalized Blinn-Phong peak, F0 0.04");
    }

    // ---------- Instancing-вариант == MeshRenderer ----------
    {
        Rig r(device);
        if (!r.rt) return;
        auto mat = LitMaterial(Color::White());
        auto* mr = AddSlab(r.scene, mat);
        const Math::Quat rot = Math::Quat::AngleAxis(60.0f, { 0, 1, 0 });
        mr->gameObject->transform.SetRotation(rot);
        Light::CreateDirectional(r.scene, Math::Quat::Identity());
        r.Render();
        const int viaRenderer = r.Px(c, c)[0];
        CHECK_MSG(Near(viaRenderer, 128, 3), "rotated slab via MeshRenderer: NdotL 0.5");

        // Тот же меш тем же материалом через DrawMeshInstanced: вариант
        // INSTANCING_ON выбирается сам, нормаль - из instance-матрицы.
        mr->SetEnabled(false);
        r.Render();   // свет залит в UBO, плиты нет
        CHECK(r.Px(c, c)[0] <= 2);
        const std::array<Math::Mat4, 1> inst{ rot.ToMat4() };
        DrawMeshInstanced(*mr->mesh, *mat, std::span<const Math::Mat4>(inst));
        CHECK_MSG(Near(r.Px(c, c)[0], viaRenderer, 2), "instanced draw lights like MeshRenderer");
    }

#if defined(FIRE2D_TEST_MESH_OUT)
    // ---------- Модель из .fmesh: текстура, UV, сабмеши ----------
    // Cube.obj, грань +Z ("Side") с checker 2x2: верх-лево красный,
    // верх-право зелёный, низ-лево синий, низ-право белый.
    for (const char* file : { "Cube_embed.fmesh", "Cube.fmesh" }) {   // вшитая / по ссылке
        Rig r(device);
        if (!r.rt) return;
        AssetManager assets;
        auto model = assets.LoadModel(std::string(FIRE2D_TEST_MESH_OUT) + "/" + file);
        CHECK_MSG(model != nullptr, file);
        if (!model) continue;
        CHECK(model->mesh->SubMeshCount() == 2);
        CHECK(model->materials.size() == 2);
        CHECK(model->importedMaterials.size() == 2 &&
              model->TextureAt(model->importedMaterials[0].baseColorTexture) != nullptr);
        auto* mr = r.scene.Instantiate<GameObject>()->AddComponent<MeshRenderer>();
        mr->SetModel(*model);
        mr->gameObject->transform.localScale = { 1.6f, 1.6f, 1.6f };   // грань [-0.8, 0.8]
        Light::CreateDirectional(r.scene, Math::Quat::Identity());
        r.Render();
        // Читаем центры четвертей грани. ReadPixels: y снизу.
        const int lo = c - 13, hi = c + 13;
        const auto tl = r.Px(lo, hi), tr = r.Px(hi, hi), bl = r.Px(lo, lo), br = r.Px(hi, lo);
        CHECK_MSG(tl[0] > 230 && tl[1] < 25 && tl[2] < 25, "top-left texel red");
        CHECK_MSG(tr[1] > 230 && tr[0] < 25 && tr[2] < 25, "top-right texel green");
        CHECK_MSG(bl[2] > 230 && bl[0] < 25 && bl[1] < 25, "bottom-left texel blue");
        CHECK_MSG(br[0] > 230 && br[1] > 230 && br[2] > 230, "bottom-right texel white");

        // Сверху видна крышка ("Cap", синяя) - второй сабмеш своим материалом.
        mr->gameObject->transform.SetRotation(Math::Quat::AngleAxis(90.0f, { 1, 0, 0 }));
        r.Render();
        const auto top = r.Px(c, c);
        CHECK_MSG(top[2] > 230 && top[0] < 25 && top[1] < 25, "second submesh draws with its own material");
    }
#endif
}
