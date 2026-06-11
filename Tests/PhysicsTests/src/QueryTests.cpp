// Raycast / RaycastAll / Overlap queries. Включая Overlap против
// TilemapCollider (composite) и PolygonCollider - регрессии на дыру
// "Overlap видел только Circle и Box".

#include "TestUtil.h"

using namespace Fire2D;
using namespace Fire2D::Math;
using TestUtil::MakeSolidTileset;

namespace {

struct StaticBody {
    GameObject go;
    template<typename T, typename... Args>
    T* Add(PhysicsWorld& world, Vec2 pos, Args&&... args) {
        go.transform.SetPosition(pos);
        auto* c = go.AddComponent<T>(std::forward<Args>(args)...);
        c->isTrigger = false;
        world.Register(c);
        return c;
    }
};

} // namespace

void RunQueryTests() {
    std::printf("=== Query Q1: raycast into circle - point/normal/distance ===\n");
    {
        PhysicsWorld world;
        StaticBody ball;
        ball.Add<CircleCollider>(world, { 5.0f, 0.0f }, 1.0f);

        auto hit = world.Raycast({ 0.0f, 0.0f }, { 1.0f, 0.0f });
        CHECK((bool)hit, "ray hits circle");
        CHECK(std::fabs(hit.distance - 4.0f) < 1e-3f, "distance = 4 (to near surface)");
        CHECK(std::fabs(hit.point.x - 4.0f) < 1e-3f, "hit point on near surface");
        CHECK(hit.normal.x < -0.9f, "normal points back at ray origin");
    }

    std::printf("=== Query Q2: raycast into box face ===\n");
    {
        PhysicsWorld world;
        StaticBody box;
        box.Add<BoxCollider>(world, { 5.0f, 0.0f }, Vec2{ 2.0f, 2.0f });
        // left face x = 4.0

        auto hit = world.Raycast({ 0.0f, 0.0f }, { 1.0f, 0.0f });
        CHECK((bool)hit, "ray hits box");
        CHECK(std::fabs(hit.distance - 4.0f) < 1e-3f, "distance to box face");
    }

    std::printf("=== Query Q3: raycast miss + maxDistance cutoff ===\n");
    {
        PhysicsWorld world;
        StaticBody ball;
        ball.Add<CircleCollider>(world, { 5.0f, 0.0f }, 1.0f);

        auto miss = world.Raycast({ 0.0f, 5.0f }, { 1.0f, 0.0f });
        CHECK(!miss, "parallel ray misses");
        auto cut = world.Raycast({ 0.0f, 0.0f }, { 1.0f, 0.0f }, 3.0f);
        CHECK(!cut, "maxDistance=3 cuts off hit at 4");
    }

    std::printf("=== Query Q4: RaycastAll sorted by distance ===\n");
    {
        PhysicsWorld world;
        StaticBody a, b;
        a.Add<CircleCollider>(world, { 8.0f, 0.0f }, 1.0f);
        b.Add<CircleCollider>(world, { 4.0f, 0.0f }, 1.0f);

        auto hits = world.RaycastAll({ 0.0f, 0.0f }, { 1.0f, 0.0f });
        CHECK(hits.size() == 2, "RaycastAll found both");
        CHECK(hits.size() == 2 && hits[0].distance < hits[1].distance,
              "sorted nearest first");
    }

    std::printf("=== Query Q5: hitTriggers filter ===\n");
    {
        PhysicsWorld world;
        StaticBody trig;
        auto* t = trig.Add<CircleCollider>(world, { 5.0f, 0.0f }, 1.0f);
        t->isTrigger = true;

        auto withT = world.Raycast({ 0, 0 }, { 1, 0 }, 100.0f, /*hitTriggers=*/true);
        auto noT   = world.Raycast({ 0, 0 }, { 1, 0 }, 100.0f, /*hitTriggers=*/false);
        CHECK((bool)withT, "trigger visible with hitTriggers=true");
        CHECK(!noT, "trigger skipped with hitTriggers=false");
    }

    std::printf("=== Query Q6: RaycastWhere predicate ===\n");
    {
        PhysicsWorld world;
        StaticBody a, b;
        auto* ca = a.Add<CircleCollider>(world, { 4.0f, 0.0f }, 1.0f);
        b.Add<CircleCollider>(world, { 8.0f, 0.0f }, 1.0f);

        auto hit = world.RaycastWhere({ 0, 0 }, { 1, 0 }, 100.0f, true,
            [ca](Collider* c) { return c != ca; });
        CHECK((bool)hit, "predicate ray hit something");
        CHECK(hit.collider != ca, "predicate skipped excluded collider");
        CHECK(std::fabs(hit.distance - 7.0f) < 1e-2f, "hit the further circle");
    }

    std::printf("=== Query Q7: OverlapCircle finds Circle/Box/Polygon ===\n");
    {
        PhysicsWorld world;
        StaticBody c1, b1, p1, far1;
        c1.Add<CircleCollider>(world, { 0.0f, 0.0f }, 0.5f);
        b1.Add<BoxCollider>(world, { 1.5f, 0.0f }, Vec2{ 1.0f, 1.0f });
        p1.Add<PolygonCollider>(world, { -1.5f, 0.0f },
            std::vector<Vec2>{ { -0.5f, -0.5f }, { 0.5f, -0.5f }, { 0.0f, 0.5f } });
        far1.Add<CircleCollider>(world, { 20.0f, 0.0f }, 0.5f);

        auto res = world.OverlapCircle({ 0.0f, 0.0f }, 2.0f);
        CHECK(res.size() == 3, "OverlapCircle found circle+box+polygon (not far one)");
    }

    std::printf("=== Query Q8: OverlapBox finds Polygon (regression) ===\n");
    {
        PhysicsWorld world;
        StaticBody p1;
        p1.Add<PolygonCollider>(world, { 0.0f, 0.0f },
            std::vector<Vec2>{ { -1.0f, -1.0f }, { 1.0f, -1.0f }, { 0.0f, 1.0f } });

        auto res = world.OverlapBox({ 0.0f, 0.0f }, { 1.0f, 1.0f });
        CHECK(res.size() == 1, "OverlapBox sees PolygonCollider");
    }

    std::printf("=== Query Q9: Overlap vs TilemapCollider (regression) ===\n");
    {
        auto ts = MakeSolidTileset();
        Tilemap map(ts);
        map.LoadFromGrid({
            {1,1,1,1,1},
        });
        // floor row y=0: world span y[0,1], x[0,5]

        PhysicsWorld world;
        TilemapCollider tmc;
        tmc.tilemap    = &map;
        tmc.gameObject = &map;
        world.Register(&tmc);

        auto inFloor  = world.OverlapCircle({ 2.5f, 0.8f }, 0.5f);
        auto aboveFar = world.OverlapCircle({ 2.5f, 3.0f }, 0.5f);
        CHECK(inFloor.size() == 1, "OverlapCircle intersecting tiles -> TilemapCollider");
        CHECK(aboveFar.empty(), "OverlapCircle above tiles -> empty");

        auto boxIn  = world.OverlapBox({ 2.5f, 1.0f }, { 1.0f, 0.5f });
        auto boxOut = world.OverlapBox({ 2.5f, 5.0f }, { 1.0f, 0.5f });
        CHECK(boxIn.size() == 1, "OverlapBox touching tiles -> TilemapCollider");
        CHECK(boxOut.empty(), "OverlapBox far above -> empty");
    }

    std::printf("=== Query Q10: ray from inside collider returns exit ===\n");
    {
        PhysicsWorld world;
        StaticBody ball;
        ball.Add<CircleCollider>(world, { 0.0f, 0.0f }, 2.0f);

        // Документированная ловушка: луч изнутри возвращает точку ВЫХОДА.
        auto hit = world.Raycast({ 0.0f, 0.0f }, { 1.0f, 0.0f });
        CHECK((bool)hit, "ray from inside hits");
        CHECK(std::fabs(hit.distance - 2.0f) < 1e-2f, "exit point at radius");
    }
}
