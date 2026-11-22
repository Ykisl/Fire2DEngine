// SkinnedMeshRenderer на устройстве: модель Skinned.fbx (EngineTests/meshes) -
// кости-объекты из скелета, поза кости меняет картинку и границы, шейпкей,
// замена индексов. Полоса 1 x 2: низ на кости Root, верх на кости Tip
// (начало Tip - на середине полосы).
//
// Камера ортографическая вдоль -Z, мир [-1, 1]; объект рендерера в (-0.5, -1),
// полоса в покое - x [-0.5, 0.5], y [-1, 1]. Материал SimpleLit без света с
// белым ambient - пиксель меша белый, фон чёрный.

#include "TestHarness.h"

#include <Fire2D/Core/AssetManager.h>
#include <Fire2D/Core/Time.h>
#include <Fire2D/Graphics/BuiltinShaders.h>
#include <Fire2D/Graphics/GraphicsContext.h>
#include <Fire2D/Graphics/Material.h>
#include <Fire2D/Graphics/Mesh.h>
#include <Fire2D/Graphics/Model.h>
#include <Fire2D/Graphics/RenderTexture.h>
#include <Fire2D/Graphics/Skeleton.h>
#include <Fire2D/Math/Quat.h>
#include <Fire2D/RHI/IRenderDevice.h>
#include <Fire2D/Scene/Camera.h>
#include <Fire2D/Scene/GameObject.h>
#include <Fire2D/Scene/Scene.h>
#include <Fire2D/Scene/SkinnedMeshRenderer.h>

#include <cmath>
#include <string>

using namespace Fire2D;

namespace {

constexpr int kSize = 64;

struct Rig {
    RHI::IRenderDevice*                      device = nullptr;
    std::shared_ptr<Graphics::RenderTexture> rt;
    Scene                                    scene;

    explicit Rig(RHI::IRenderDevice* d) : device(d) {
        rt = Graphics::RenderTexture::CreateForCamera(kSize, kSize);
        auto* cam = scene.Instantiate<GameObject>()->AddComponent<Camera>(2.0f);
        cam->SetViewport(kSize, kSize);
        cam->SetPosition(Math::Vec3{ 0.0f, 0.0f, 5.0f });
        cam->MakeMain();
        scene.renderSettings.ambientMode     = AmbientMode::Flat;
        scene.renderSettings.ambientSkyColor = Color::White();
    }
    ~Rig() {
        if (device) device->BindRenderTarget(nullptr);
        Graphics::SetMainCamera(nullptr);
    }
    void Render() {
        Time::SetFrameCount(Time::FrameCount() + 1);   // как Application::Frame
        scene.Update(0.016f);
        device->BindRenderTarget(rt->Handle());
        device->SetClearColor(Color{ 0, 0, 0, 1 });
        device->Clear(RHI::ClearFlag_Color | RHI::ClearFlag_Depth);
        scene.Render();
    }
    // Мир [-1, 1] -> пиксель (y снизу).
    int Lum(float wx, float wy) {
        const int x = int((wx + 1.0f) * 0.5f * kSize), y = int((wy + 1.0f) * 0.5f * kSize);
        uint8_t p[4] = { 0, 0, 0, 0 };
        device->ReadPixelsRGBA8(x, y, 1, 1, p);
        return p[0];
    }
};

bool Near(Math::Vec3 a, Math::Vec3 b, float eps = 1e-4f) {
    return std::fabs(a.x - b.x) < eps && std::fabs(a.y - b.y) < eps && std::fabs(a.z - b.z) < eps;
}

} // namespace

void RunSkinnedMeshTests(RHI::IRenderDevice* device) {
    Test::Suite suite("SkinnedMesh");
#if defined(FIRE2D_TEST_MESH_OUT)
    Rig r(device);
    if (!r.rt) { CHECK(false); return; }
    AssetManager assets;
    auto model = assets.LoadModel(std::string(FIRE2D_TEST_MESH_OUT) + "/Skinned.fmesh");
    CHECK(model != nullptr);
    if (!model) return;
    CHECK(model->skeleton != nullptr && model->skeleton->bones.size() == 4);
    CHECK(model->mesh->HasBoneWeights() && model->mesh->GetBindposes().size() == 4);
    CHECK(model->mesh->BlendShapeCount() == 1 && model->mesh->GetBlendShapeIndex("Smile") == 0);
    CHECK(model->mesh->GetUV2().size() == model->mesh->VertexCount());

    auto* go  = r.scene.Instantiate<GameObject>();
    go->transform.localPosition = { -0.5f, -1.0f, 0.0f };
    auto* smr = go->AddComponent<SkinnedMeshRenderer>();
    GameObject* root = smr->SetModel(*model);
    auto mat = std::make_shared<Graphics::Material>(Graphics::BuiltinShaders::SimpleLit());
    smr->materials = { mat };

    // Кости - объекты сцены под рендерером, по скелету модели.
    CHECK(root && root->name == "Armature" && root->GetParent() == go);
    CHECK(smr->bones.size() == 4);
    GameObject* tip = smr->FindBone("Tip");
    CHECK(tip && tip->GetParent() == smr->FindBone("Root"));
    CHECK(smr->FindBone("End") && !smr->FindBone("Nope"));
    if (!tip) return;

    // Покой: полоса на месте.
    r.Render();
    CHECK_MSG(r.Lum(0.0f, 0.0f) > 240, "rest pose: strip center");
    CHECK_MSG(r.Lum(0.25f, 0.9f) > 240, "rest pose: top right of the strip");
    CHECK_MSG(r.Lum(0.75f, 0.0f) < 10, "rest pose: background");
    CHECK(Near(smr->Bounds().Min(), { -0.5f, -1.0f, 0.0f }) && Near(smr->Bounds().Max(), { 0.5f, 1.0f, 0.0f }));

    // Tip повёрнут на 90° вокруг Z: верх (1,2)->(-1,2), (0,2)->(-1,1) локально.
    tip->transform.localRotation = Math::Quat::AngleAxis(90.0f, { 0, 0, 1 });
    r.Render();
    CHECK_MSG(r.Lum(0.25f, 0.9f) < 10, "bent: top right left the frame");
    CHECK_MSG(r.Lum(0.25f, -0.9f) > 240, "bent: bottom stays");
    CHECK_MSG(r.Lum(-0.8f, 0.1f) > 240, "bent: top swung left");   // локально (-0.3, 1.1)
    CHECK_MSG(r.Lum(-0.8f, 0.1f) > 240 && r.Lum(-0.8f, -0.9f) < 10, "bent: left of the strip only above Tip");
    CHECK(Near(smr->Bounds().Min(), { -1.5f, -1.0f, 0.0f }) && Near(smr->Bounds().Max(), { 0.5f, 1.0f, 0.0f }));

    // Объект рендерера двигает всё вместе с костями (кости - его потомки).
    go->transform.localPosition = { -0.25f, -1.0f, 0.0f };
    r.Render();
    CHECK(Near(smr->Bounds().Min(), { -1.25f, -1.0f, 0.0f }));
    go->transform.localPosition = { -0.5f, -1.0f, 0.0f };

    // Шейпкей: верх +0.5 по Z при 100, половина при 50.
    tip->transform.localRotation = Math::Quat::Identity();
    CHECK(smr->SetBlendShapeWeight("Smile", 100.0f));
    CHECK(!smr->SetBlendShapeWeight("Nope", 100.0f));
    r.Render();
    CHECK_NEAR(smr->Bounds().Max().z, 0.5, 1e-4);
    smr->SetBlendShapeWeight(0, 50.0f);
    CHECK_NEAR(smr->GetBlendShapeWeight(0), 50.0, 1e-6);
    r.Render();
    CHECK_NEAR(smr->Bounds().Max().z, 0.25, 1e-4);

    // Скиннинг раз за кадр: в одном кадре - тот же меш.
    auto a = smr->SkinnedMesh(), b = smr->SkinnedMesh();
    CHECK(a && a == b && a != model->mesh);

    // Замена индексов (одежда скрывает треугольник): остаётся один.
    const auto idx = model->mesh->GetIndices();
    CHECK(idx.size() == 6);
    if (idx.size() == 6) {
        const uint32_t first[3] = { idx[0], idx[1], idx[2] };
        CHECK(model->mesh->SetIndices(first, { Graphics::SubMesh{ 0, 3 } }));
        r.Render();
        CHECK(smr->SkinnedMesh()->IndexCount() == 3);
    }

    // Кость уничтожена отдельно от модели (кости - слабые ссылки): её вершины и вершины
    // её потомков - в позе привязки, память после конца кадра не читается.
    smr->SetBlendShapeWeight(0, 0.0f);
    tip->transform.localRotation = Math::Quat::AngleAxis(90.0f, { 0, 0, 1 });
    r.Render();
    CHECK(smr->Bounds().Min().x < -1.4f);
    tip->Destroy();
    r.Render();             // PurgeDestroyed: Tip и End освобождены
    r.Render();
    CHECK_MSG(!smr->FindBone("Tip") && !smr->FindBone("End") && smr->FindBone("Root"),
              "destroyed bones (with their children) are gone from bones");
    CHECK_MSG(smr->bones.size() == 4 && !smr->bones[2] && !smr->bones[3], "the slots stay, empty");
    CHECK_MSG(Near(smr->Bounds().Min(), { -0.5f, -1.0f, 0.0f }),
              "vertices of a destroyed bone are back in the bind pose");

    // Меш без скина и шейпкеев рисуется как есть (SkinnedMesh == sharedMesh).
    smr->sharedMesh = nullptr;
    CHECK(smr->SkinnedMesh() == nullptr);
#else
    (void)device;
#endif
}
