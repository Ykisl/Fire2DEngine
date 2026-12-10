// Frustum culling в Scene::Render + границы рендереров (Renderer::WorldBounds).
//
// Сцена: рендерер с заданными границами рисуется, пока бокс задевает пирамиду
// камеры; nullopt - рисуется всегда; frustumCulling=false / нет камеры - всё;
// RenderStats считает нарисованные и отсечённые; порядок равных ключей
// (instantiate) не сломан картой индексов.
//
// Границы: каждый встроенный рендерер обязан покрыть то, что рисует, в позе
// отрисовки (интерполяция тела), иначе отсечение срезало бы видимое у края.
// Пиксельная проверка "с отсечением и без кадр одинаков" - RenderTests.
#include "TestHarness.h"
#include "Suites.h"

#include <Fire2D/Graphics/GraphicsContext.h>
#include <Fire2D/Graphics/Shape.h>
#include <Fire2D/Graphics/Sprite.h>
#include <Fire2D/Graphics/SpriteCorners.h>
#include <Fire2D/Graphics/Texture.h>
#include <Fire2D/Math/Quat.h>
#include <Fire2D/Scene/Camera.h>
#include <Fire2D/Scene/GameObject.h>
#include <Fire2D/Scene/LineRenderer.h>
#include <Fire2D/Scene/MeshRenderer.h>
#include <Fire2D/Scene/Renderer.h>
#include <Fire2D/Scene/Scene.h>
#include <Fire2D/Scene/ShapeRenderer.h>
#include <Fire2D/Scene/SpriteRenderer.h>
#include <Fire2D/Tilemap/Tilemap.h>
#include <Fire2D/Tilemap/TilemapRenderer.h>
#include <Fire2D/Tilemap/Tileset.h>

#include <cmath>
#include <memory>
#include <optional>
#include <vector>

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {

// Рендерер с границами, заданными тестом; пишет свой id в общий журнал.
struct BoundsRenderer : public Renderer {
    std::optional<Bounds> bounds;
    std::vector<int>*     log = nullptr;
    int                   id  = 0;
    int                   renders = 0;
    std::optional<Bounds> WorldBounds() const override { return bounds; }
    void Render(Graphics::RenderContext&) override {
        ++renders;
        if (log) log->push_back(id);
    }
};

BoundsRenderer* AddBox(Scene& scene, std::optional<Bounds> b, int id = 0, std::vector<int>* log = nullptr) {
    auto* r = scene.Instantiate<GameObject>()->AddComponent<BoundsRenderer>();
    r->bounds = b; r->id = id; r->log = log;
    return r;
}

// Сдвиг позы отрисовки (как интерполирующее тело): RenderPosition != transform.
struct RenderOffset : public Component {
    Vec2 at;
    bool RenderPositionOverride(float, Vec2& out) const override { out = at; return true; }
};

// Текстура без GPU-ресурса: SpriteRenderer'у для границ нужен лишь не-null.
std::shared_ptr<Graphics::Texture> DummyTexture() {
    return Graphics::Texture::FromBorrowedHandle(nullptr, nullptr);
}

bool ContainsAll(const Bounds& b, const Vec3* pts, int n, float eps = 1e-4f) {
    const Vec3 mn = b.Min(), mx = b.Max();
    for (int i = 0; i < n; ++i) {
        const Vec3 p = pts[i];
        if (p.x < mn.x - eps || p.x > mx.x + eps || p.y < mn.y - eps || p.y > mx.y + eps ||
            p.z < mn.z - eps || p.z > mx.z + eps) return false;
    }
    return true;
}

bool Near3(Vec3 a, Vec3 b, float eps = 1e-4f) {
    return std::fabs(a.x - b.x) <= eps && std::fabs(a.y - b.y) <= eps && std::fabs(a.z - b.z) <= eps;
}

} // namespace

void RunCullingTests() {
    Test::Suite s("Culling");

    // ---------- Scene::Render: ortho-камера, x/y в [-10, 10] ----------
    {
        Scene scene;
        Camera::CreateOrthographic(scene, 20.0f);                    // viewport 1x1 headless - aspect 1
        auto* inside   = AddBox(scene, Bounds({ 0, 0, 0 }, { 1, 1, 0 }));
        auto* edge     = AddBox(scene, Bounds({ 10.4f, 0, 0 }, { 1, 1, 0 }));
        auto* outside  = AddBox(scene, Bounds({ 10.6f, 0, 0 }, { 1, 1, 0 }));
        auto* farAway  = AddBox(scene, Bounds({ 0, -500, 0 }, { 2, 2, 0 }));
        auto* noBounds = AddBox(scene, std::nullopt);
        auto* deep     = AddBox(scene, Bounds({ 0, 0, -2000 }, { 1, 1, 1 }));   // за far (1000)
        scene.Update(0.016f);
        scene.Render();
        CHECK(inside->renders == 1 && edge->renders == 1);
        CHECK_MSG(outside->renders == 0 && farAway->renders == 0, "boxes fully outside the view are culled");
        CHECK_MSG(deep->renders == 0, "beyond the far plane is culled");
        CHECK_MSG(noBounds->renders == 1, "a renderer without bounds is never culled");
        CHECK(scene.LastRenderStats().rendered == 3 && scene.LastRenderStats().frustumCulled == 3);

        // Камера сдвинулась - объект попал в кадр в том же кадре.
        Graphics::MainCamera()->SetPosition(Vec2{ 0, -495 });
        scene.Render();
        CHECK_MSG(farAway->renders == 1 && inside->renders == 1, "culling follows the camera every frame");

        // Отсечение выключено - рисуется всё.
        Graphics::MainCamera()->frustumCulling = false;
        scene.Render();
        CHECK(outside->renders == 1 && deep->renders == 1);
        CHECK(scene.LastRenderStats().rendered == 6 && scene.LastRenderStats().frustumCulled == 0);
        Graphics::MainCamera()->frustumCulling = true;

        // cullingMask - отдельный фильтр: не считается отсечением пирамидой.
        Graphics::MainCamera()->SetPosition(Vec2{ 0, 0 });
        inside->renderLayer = 5;
        Graphics::MainCamera()->cullingMask = RenderLayerMask::Everything();
        Graphics::MainCamera()->cullingMask.Remove(5);
        scene.Render();
        CHECK(inside->renders == 2);
        CHECK(scene.LastRenderStats().rendered == 2 && scene.LastRenderStats().frustumCulled == 3);
    }

    // ---------- нет камеры (headless) - ничего не отсекается ----------
    {
        Scene scene;
        auto* far = AddBox(scene, Bounds({ 1e6f, 0, 0 }, { 1, 1, 1 }));
        scene.Update(0.016f);
        scene.Render();
        CHECK(far->renders == 1 && scene.LastRenderStats().frustumCulled == 0);
    }

    // ---------- perspective: позади камеры и за far ----------
    {
        Scene scene;
        Camera::CreatePerspective(scene, 60.0f, 0.1f, 100.0f);       // (0, 0, 10), смотрит вдоль -Z
        auto* front  = AddBox(scene, Bounds({ 0, 0, 0 }, { 1, 1, 1 }));
        auto* behind = AddBox(scene, Bounds({ 0, 0, 20 }, { 1, 1, 1 }));
        auto* beyond = AddBox(scene, Bounds({ 0, 0, -200 }, { 1, 1, 1 }));
        auto* side   = AddBox(scene, Bounds({ 50, 0, 0 }, { 1, 1, 1 }));
        scene.Update(0.016f);
        scene.Render();
        CHECK(front->renders == 1);
        CHECK_MSG(behind->renders == 0 && beyond->renders == 0 && side->renders == 0,
                  "perspective culls behind, beyond far and to the side");
    }

    // ---------- порядок равных ключей - instantiate (карта индексов) ----------
    {
        Scene scene;
        Camera::CreateOrthographic(scene, 20.0f);
        std::vector<int> log;
        for (int i = 0; i < 40; ++i) AddBox(scene, Bounds({ 0, 0, 0 }, { 1, 1, 0 }), i, &log);
        scene.Update(0.016f);
        scene.Render();
        bool ordered = log.size() == 40;
        for (int i = 0; ordered && i < 40; ++i) ordered = log[i] == i;
        CHECK_MSG(ordered, "equal sort keys keep instantiate order");
    }

    // ---------- SpriteRenderer: углы батча, pivot, масштаб родителя, поворот ----------
    {
        Scene scene;
        auto* go = scene.Instantiate<GameObject>();
        go->transform.SetPosition(Vec3{ 3, 4, 1 });
        auto* sr = go->AddComponent<SpriteRenderer>();
        CHECK_MSG(sr->WorldBounds() && sr->WorldBounds()->extents == Vec3(0, 0, 0),
                  "sprite without texture: a point at its position");
        sr->SetTexture(DummyTexture());
        sr->size = { 2, 1 };
        sr->sprite->pivot = { 0, 0 };
        std::optional<Bounds> b = sr->WorldBounds();
        CHECK(b && Near3(b->Min(), { 3, 4, 1 }) && Near3(b->Max(), { 5, 5, 1 }));

        // Родитель масштабирует, Z-поворот на 90°: ширина и высота меняются местами.
        auto* parent = scene.Instantiate<GameObject>();
        parent->transform.localScale = { 2, 2, 1 };
        go->SetParent(parent);
        go->transform.localPosition = { 0, 0, 0 };
        sr->sprite->pivot = { 0.5f, 0.5f };
        go->transform.SetRotation2D(1.5707963f);
        b = sr->WorldBounds();
        CHECK(b && Near3(b->Size(), { 2, 4, 0 }, 1e-3f));

        // Настоящая 3D-геометрия (yaw 90°): спрайт встал ребром, глубина - по Z.
        go->transform.SetRotation(Quat::AngleAxis(90.0f, Vec3{ 0, 1, 0 }));
        b = sr->WorldBounds();
        CHECK_MSG(b && b->Size().x < 1e-3f && std::fabs(b->Size().z - 4.0f) < 1e-3f,
                  "3D-rotated sprite bounds follow the real per-vertex Z");

        // Legacy perspectiveStrength: те же углы, что считает батч.
        sr->perspectiveStrength = 0.7f;
        go->transform.SetRotation(Quat::AngleAxis(50.0f, Vec3{ 0, 1, 0 }));
        Graphics::Sprite ref;
        ref.position = go->transform.position();
        ref.size     = { 4, 2 };
        ref.origin   = sr->sprite->pivot;
        ref.rotation = go->transform.rotation();
        ref.perspectiveStrength = 0.7f;
        Vec3 c[4];
        Graphics::ComputeSpriteCorners(ref, c);
        b = sr->WorldBounds();
        CHECK_MSG(b && ContainsAll(*b, c, 4), "fake-perspective sprite bounds = batch corners");
    }

    // ---------- поза отрисовки, а не transform (интерполяция тела) ----------
    {
        Scene scene;
        auto* go = scene.Instantiate<GameObject>();
        go->transform.SetPosition(Vec2{ 100, 0 });
        auto* off = go->AddComponent<RenderOffset>();
        off->at = { -7, 2 };
        auto* sr = go->AddComponent<SpriteRenderer>();
        sr->SetTexture(DummyTexture());
        auto* mr = scene.Instantiate<GameObject>()->AddComponent<MeshRenderer>();
        mr->gameObject->AddComponent<RenderOffset>()->at = { 12, -3 };
        const std::optional<Bounds> sb = sr->WorldBounds();
        CHECK_MSG(sb && Near3(sb->center, { -7, 2, 0 }), "sprite bounds use the interpolated render pose");
        CHECK_MSG(Near3(mr->Bounds().center, { 12, -3, 0 }), "mesh bounds use the interpolated render pose");
    }

    // ---------- LineRenderer: полутолщина и miter-углы, z = 0 ----------
    {
        Scene scene;
        auto* go = scene.Instantiate<GameObject>();
        go->transform.SetPosition(Vec3{ 0, 0, 7 });
        auto* lr = go->AddComponent<LineRenderer>();
        lr->SetPoints({ { 0, 0 }, { 4, 0 }, { 4, 1 } });
        lr->thickness = 0.2f;
        lr->join = Graphics::LineJoin::Bevel;
        std::optional<Bounds> b = lr->WorldBounds();
        CHECK(b && Near3(b->Min(), { -0.1f, -0.1f, 0 }) && Near3(b->Max(), { 4.1f, 1.1f, 0 }));
        lr->join = Graphics::LineJoin::Miter;
        lr->miterLimit = 4.0f;                                       // острый угол выезжает до 4 полутолщин
        b = lr->WorldBounds();
        CHECK_MSG(b && Near3(b->Max(), { 4.4f, 1.4f, 0 }), "miter corners are inside line bounds");
    }

    // ---------- ShapeRenderer: тесселированные точки при повороте объекта ----------
    // Круг вне центра объекта, объект повёрнут на 45°: центр круга уходит на ось
    // X (14.14, 0), край - до x = 15.14. Оценка "квадрат радиуса контрол-точек"
    // давала 14.2 - край круга пропал бы у границы кадра.
    {
        Scene scene;
        auto* go = scene.Instantiate<GameObject>();
        auto* sh = go->AddComponent<ShapeRenderer>();
        sh->AddCircle({ 10, -10 }, 1.0f, 64);
        go->transform.SetRotation2D(0.7853982f);
        const std::optional<Bounds> b = sh->WorldBounds();
        CHECK_MSG(b && b->Max().x > 15.1f, "rotated off-center circle stays inside shape bounds");
        CHECK(b && b->Min().z == 0.0f && b->Max().z == 0.0f);
    }

    // ---------- TilemapRenderer: занятые чанки + позиция карты, z = 0 ----------
    {
        Scene scene;
        auto ts = std::make_shared<Tileset>();
        TileDef def; def.uvRect = { 0, 0, 1, 1 }; def.solid = true;
        ts->Define(1, def);
        auto* map = scene.Instantiate<Tilemap>(ts);
        map->transform.SetPosition(Vec3{ 5, 0, 3 });
        auto* tr = map->GetComponent<TilemapRenderer>();
        CHECK(tr != nullptr);
        if (tr) {
            std::optional<Bounds> b = tr->WorldBounds();
            CHECK_MSG(b && b->extents == Vec3(0, 0, 0), "empty tilemap: a point");
            map->SetTile(0, 0, 1);
            b = tr->WorldBounds();
            CHECK(b && Near3(b->Min(), { 5, 0, 0 }) && Near3(b->Max(), { 5 + 32, 32, 0 }));
        }
    }
}
