// Edge cases: тайлы в отрицательных координатах (SplitCoord floor-деление),
// сдвинутый Tilemap (transform offset), KinematicBody2D с Collider::offset,
// determinism, zero-delta.

#include "TestUtil.h"

using namespace Fire2D;
using namespace Fire2D::Math;
using TestUtil::MakeSolidTileset;

void RunEdgeCaseTests() {
    const float R  = 0.3f;
    const float HH = 0.85f;
    const float dt = 1.0f / 60.0f;

    std::printf("=== EdgeCase E1: tiles at negative coordinates ===\n");
    {
        auto ts = MakeSolidTileset();
        Tilemap map(ts);
        // Пол на y=-3, x=-5..-1 (целиком в отрицательной зоне).
        for (int x = -5; x <= -1; ++x) map.SetTile(x, -3, 1);
        // floor span: y[-3,-2] => top = -2.0

        PhysicsWorld world;
        TilemapCollider tmc;
        tmc.tilemap    = &map;
        tmc.gameObject = &map;
        world.Register(&tmc);

        Vec2 pos{ -3.0f, -2.0f + HH + 0.5f };
        Vec2 vel{ 0, 0 };
        bool grounded = false;
        int groundedFrames = 0;
        for (int i = 0; i < 120; ++i) {
            if (grounded && vel.y <= 0.0f) vel.y = -2.0f;
            else if (!grounded)            vel.y -= 25.0f * dt;
            auto hit = world.SweepCapsule(pos, R, HH, { 0.0f, vel.y * dt });
            pos = hit.position;
            if (hit.grounded) vel.y = 0;
            grounded = hit.grounded;
            if (i > 30 && grounded) groundedFrames++;
        }
        CHECK(groundedFrames > 80, "grounded on negative-coordinate tiles");
        CHECK(std::fabs(pos.y - (-2.0f + HH)) < 0.02f, "rests at negative floor top");
        CHECK(std::fabs(pos.x + 3.0f) < 1e-3f, "no drift at negative coords");
    }

    std::printf("=== EdgeCase E2: moved tilemap (transform offset) ===\n");
    {
        auto ts = MakeSolidTileset();
        Tilemap map(ts);
        map.LoadFromGrid({
            {1,1,1,1,1},
        });
        map.transform.SetPosition({ 100.0f, 50.0f });
        // floor top теперь на y = 50 + 1 = 51, x span [100, 105]

        PhysicsWorld world;
        TilemapCollider tmc;
        tmc.tilemap    = &map;
        tmc.gameObject = &map;
        world.Register(&tmc);

        Vec2 pos{ 102.5f, 51.0f + HH + 0.5f };
        Vec2 vel{ 0, 0 };
        bool grounded = false;
        int groundedFrames = 0;
        for (int i = 0; i < 120; ++i) {
            if (grounded && vel.y <= 0.0f) vel.y = -2.0f;
            else if (!grounded)            vel.y -= 25.0f * dt;
            auto hit = world.SweepCapsule(pos, R, HH, { 0.0f, vel.y * dt });
            pos = hit.position;
            if (hit.grounded) vel.y = 0;
            grounded = hit.grounded;
            if (i > 30 && grounded) groundedFrames++;
        }
        CHECK(groundedFrames > 80, "grounded on offset tilemap");
        CHECK(std::fabs(pos.y - (51.0f + HH)) < 0.02f, "rests at offset floor top");
    }

    std::printf("=== EdgeCase E3: KinematicBody2D honors Collider::offset ===\n");
    {
        auto ts = MakeSolidTileset();
        Tilemap map(ts);
        map.LoadFromGrid({
            {1,1,1,1,1,1,1,1,1,1},
        });
        // floor top = 1.0

        PhysicsWorld world;
        Physics::SetCurrent(&world);
        TilemapCollider tmc;
        tmc.tilemap    = &map;
        tmc.gameObject = &map;
        world.Register(&tmc);

        // Капсула с offset {0, +0.85}: transform = "ступни" (feet pivot).
        GameObject player;
        auto* cap = player.AddComponent<CapsuleCollider>(R, HH);
        cap->isTrigger = false;
        cap->offset = { 0.0f, HH };
        auto* body = player.AddComponent<KinematicBody2D>();
        body->autoMove = false;
        body->OnStart();   // headless: вручную (нет Scene lifecycle)

        player.transform.SetPosition({ 5.0f, 1.0f + 0.5f });   // ступни чуть над полом
        float velY = 0.0f;
        bool grounded = false;
        for (int i = 0; i < 120; ++i) {
            if (grounded && velY <= 0.0f) velY = -2.0f;
            else if (!grounded)            velY -= 25.0f * dt;
            auto r = body->MoveAndCollide({ 0.0f, velY * dt });
            if (r.hitY) velY = 0;
            grounded = r.grounded;
        }
        // Капсула стоит на полу: capsule center = floorTop + HH = 1.85;
        // transform (ступни) = capsule center - offset = 1.0.
        const float feetY = player.transform.position().y;
        CHECK(grounded, "offset body grounded");
        CHECK(std::fabs(feetY - 1.0f) < 0.02f,
              "feet pivot rests exactly on floor top (offset honored)");

        Physics::SetCurrent(nullptr);
    }

    std::printf("=== EdgeCase E4: determinism (two identical runs) ===\n");
    {
        auto runOnce = [](float& outX, float& outY) {
            auto ts = MakeSolidTileset();
            Tilemap map(ts);
            map.LoadFromGrid({
                {1,0,0,0,0,0,0,0,0,1},
                {1,0,0,1,0,0,0,0,0,1},
                {1,1,1,1,1,1,1,1,1,1},
            });
            PhysicsWorld world;
            TilemapCollider tmc;
            tmc.tilemap    = &map;
            tmc.gameObject = &map;
            world.Register(&tmc);

            Vec2 pos{ 1.5f, 3.0f };
            Vec2 vel{ 4.0f, 0.0f };
            const float dtL = 1.0f / 60.0f;
            for (int i = 0; i < 200; ++i) {
                vel.y -= 25.0f * dtL;
                auto hit = world.SweepCapsule(pos, 0.3f, 0.85f, vel * dtL);
                pos = hit.position;
                if (hit.hitWall) vel.x = -vel.x;   // bounce off walls
                if (hit.grounded || hit.ceiling) vel.y = 0;
            }
            outX = pos.x; outY = pos.y;
        };
        float x1, y1, x2, y2;
        runOnce(x1, y1);
        runOnce(x2, y2);
        CHECK(x1 == x2 && y1 == y2, "two identical runs are bit-identical");
    }

    std::printf("=== EdgeCase E5: zero delta on floor keeps grounded, no move ===\n");
    {
        auto ts = MakeSolidTileset();
        Tilemap map(ts);
        map.LoadFromGrid({
            {1,1,1,1,1},
        });
        PhysicsWorld world;
        TilemapCollider tmc;
        tmc.tilemap    = &map;
        tmc.gameObject = &map;
        world.Register(&tmc);

        const Vec2 start{ 2.5f, 1.0f + HH };   // ровно на полу
        auto hit = world.SweepCapsule(start, R, HH, { 0.0f, 0.0f });
        CHECK(std::fabs(hit.position.x - start.x) < 1e-5f &&
              std::fabs(hit.position.y - start.y) < 1e-3f,
              "zero delta does not move the body");
        CHECK(hit.grounded, "zero delta on floor reports grounded (probe)");
    }
}
