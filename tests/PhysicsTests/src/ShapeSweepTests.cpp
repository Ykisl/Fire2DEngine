// Sweep против обычных коллайдеров (Box/Circle/Polygon) - покрытие
// detail::CapsuleVsColliderContact (body OBB + 2 cap circles синтез) и
// SweepAABB против polygon-склонов.

#include "TestUtil.h"

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {

// Host для коллайдера: headless GameObject + ручная регистрация в world
// (Collider::OnAttach без Scene не регистрируется).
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

void RunShapeSweepTests() {
    const float R  = 0.3f;
    const float HH = 0.85f;
    const float dt = 1.0f / 60.0f;
    constexpr float g = 25.0f;

    std::printf("=== ShapeSweep S1: capsule rests on BoxCollider floor ===\n");
    {
        PhysicsWorld world;
        StaticBody floor;
        floor.Add<BoxCollider>(world, { 0.0f, -0.5f }, Vec2{ 20.0f, 1.0f });
        // floor top = 0.0

        Vec2 pos{ 0.0f, HH + 0.5f };
        Vec2 vel{ 0, 0 };
        bool grounded = false;
        int groundedFrames = 0;
        for (int i = 0; i < 120; ++i) {
            if (grounded && vel.y <= 0.0f) vel.y = -2.0f;
            Vec2 delta{ 0.0f, vel.y * dt - 0.5f * g * dt * dt };
            vel.y -= g * dt;
            auto hit = world.SweepCapsule(pos, R, HH, delta);
            pos = hit.position;
            if (hit.grounded || hit.ceiling) vel.y = 0;
            grounded = hit.grounded;
            if (grounded) groundedFrames++;
        }
        CHECK(groundedFrames > 100, "capsule grounded on box floor");
        CHECK(std::fabs(pos.y - HH) < 0.02f, "capsule rests at floor top + halfHeight");
        CHECK(std::fabs(pos.x) < 1e-3f, "no horizontal drift on box floor");
    }

    std::printf("=== ShapeSweep S2: capsule walk into Box wall -> hitWall ===\n");
    {
        PhysicsWorld world;
        StaticBody floor, wall;
        floor.Add<BoxCollider>(world, { 0.0f, -0.5f }, Vec2{ 20.0f, 1.0f });
        wall.Add<BoxCollider>(world, { 5.5f, 1.0f }, Vec2{ 1.0f, 2.0f });
        // wall left face x = 5.0

        Vec2 pos{ 3.0f, HH };
        bool sawWall = false;
        for (int i = 0; i < 90; ++i) {
            auto hit = world.SweepCapsule(pos, R, HH, { 7.0f * dt, -0.01f });
            pos = hit.position;
            if (hit.hitWall) sawWall = true;
        }
        CHECK(sawWall, "hitWall against BoxCollider wall");
        CHECK(pos.x < 5.0f - R + 0.02f, "stopped at wall face");
    }

    std::printf("=== ShapeSweep S3: capsule depenetrates from CircleCollider ===\n");
    {
        PhysicsWorld world;
        StaticBody ball;
        ball.Add<CircleCollider>(world, { 0.0f, 0.0f }, 1.0f);

        // Капсула стартует пересекаясь с кругом сбоку - должна вытолкнуться.
        Vec2 pos{ 1.0f, 0.0f };   // дистанция 1.0 < R_circle(1.0) + R_cap(0.3)
        auto hit = world.SweepCapsule(pos, R, HH, { 0.0f, 0.0f });
        const float dist = std::fabs(hit.position.x);
        CHECK(hit.hit, "overlap detected");
        CHECK(dist > 1.2f, "pushed out of circle (x > 1.2)");
    }

    std::printf("=== ShapeSweep S4: capsule stands on 30-degree polygon slope ===\n");
    {
        PhysicsWorld world;
        StaticBody slope;
        // Треугольник: (0,0) (6,0) (6, 3.46) - наклон ~30° (tan30=0.577).
        slope.Add<PolygonCollider>(world, { 0.0f, 0.0f },
            std::vector<Vec2>{ { 0.0f, 0.0f }, { 6.0f, 0.0f }, { 6.0f, 3.46f } });

        // Ставим капсулу над серединой склона и даём осесть.
        // surface y при x=3: 3*0.5767 = 1.73.
        Vec2 pos{ 3.0f, 1.73f + HH + 0.3f };
        Vec2 vel{ 0, 0 };
        bool grounded = false;
        int groundedFrames = 0;
        for (int i = 0; i < 120; ++i) {
            if (grounded && vel.y <= 0.0f) vel.y = -2.0f;
            Vec2 delta{ 0.0f, vel.y * dt - 0.5f * g * dt * dt };
            vel.y -= g * dt;
            auto hit = world.SweepCapsule(pos, R, HH, delta);
            pos = hit.position;
            if (hit.grounded || hit.ceiling) vel.y = 0;
            grounded = hit.grounded;
            if (i > 30 && grounded) groundedFrames++;
        }
        CHECK(groundedFrames > 80, "grounded on 30-degree slope");
        // Floor-вертикализация держит X (slope normal ny=cos30=0.87 > cos45).
        CHECK(std::fabs(pos.x - 3.0f) < 0.25f, "minimal slide on 30-degree slope");
    }

    std::printf("=== ShapeSweep S5: SweepAABB walks up polygon slope ===\n");
    {
        PhysicsWorld world;
        StaticBody slope, floor;
        floor.Add<BoxCollider>(world, { 0.0f, -0.5f }, Vec2{ 30.0f, 1.0f });
        slope.Add<PolygonCollider>(world, { 0.0f, 0.0f },
            std::vector<Vec2>{ { 2.0f, 0.0f }, { 8.0f, 0.0f }, { 8.0f, 3.0f } });

        Vec2 pos{ 0.0f, 0.45f };
        Vec2 vel{ 3.0f, 0.0f };
        for (int i = 0; i < 240; ++i) {
            if (vel.y > -10.0f) vel.y -= g * dt;
            auto hit = world.SweepAABB(pos, { 0.45f, 0.45f }, { vel.x * dt, vel.y * dt });
            pos = hit.position;
            if (hit.grounded || hit.ceiling) vel.y = 0;
        }
        CHECK(pos.x > 5.0f, "AABB progressed up the slope");
        CHECK(pos.y > 1.2f, "AABB gained height on slope");
    }

    std::printf("=== ShapeSweep S6: circle (degenerate capsule) vs Box wall ===\n");
    {
        PhysicsWorld world;
        StaticBody floor, wall;
        floor.Add<BoxCollider>(world, { 0.0f, -0.5f }, Vec2{ 20.0f, 1.0f });
        wall.Add<BoxCollider>(world, { 4.5f, 1.0f }, Vec2{ 1.0f, 2.0f });

        const float rad = 0.4f;
        Vec2 pos{ 2.0f, rad };
        bool sawWall = false;
        for (int i = 0; i < 90; ++i) {
            auto hit = world.SweepCapsule(pos, rad, rad, { 6.0f * dt, -0.01f });
            pos = hit.position;
            if (hit.hitWall) sawWall = true;
        }
        CHECK(sawWall, "circle hitWall vs BoxCollider");
        CHECK(pos.x < 4.0f - rad + 0.02f, "circle stopped at box wall face");
    }

    std::printf("=== ShapeSweep S7: capsule top cap hits Box ceiling ===\n");
    {
        PhysicsWorld world;
        StaticBody floor, ceiling;
        floor.Add<BoxCollider>(world, { 0.0f, -0.5f }, Vec2{ 20.0f, 1.0f });
        ceiling.Add<BoxCollider>(world, { 0.0f, 3.0f }, Vec2{ 20.0f, 1.0f });
        // ceiling bottom = 2.5

        Vec2 pos{ 0.0f, HH };
        Vec2 vel{ 0.0f, 12.0f };
        bool sawCeiling = false;
        for (int i = 0; i < 60; ++i) {
            Vec2 delta{ 0.0f, vel.y * dt - 0.5f * g * dt * dt };
            vel.y -= g * dt;
            auto hit = world.SweepCapsule(pos, R, HH, delta);
            pos = hit.position;
            if (hit.ceiling) { sawCeiling = true; vel.y = std::min(vel.y, 0.0f); }
            if (hit.grounded) vel.y = std::max(vel.y, 0.0f);
        }
        CHECK(sawCeiling, "ceiling flag against box ceiling");
        CHECK(pos.y < 2.5f - HH + 0.05f, "capsule did not pass through ceiling");
    }

    std::printf("=== ShapeSweep S8: triggers are not solid for sweep ===\n");
    {
        PhysicsWorld world;
        StaticBody floor, trig;
        floor.Add<BoxCollider>(world, { 0.0f, -0.5f }, Vec2{ 20.0f, 1.0f });
        auto* t = trig.Add<BoxCollider>(world, { 3.0f, 1.0f }, Vec2{ 1.0f, 2.0f });
        t->isTrigger = true;

        Vec2 pos{ 0.0f, HH };
        for (int i = 0; i < 120; ++i) {
            auto hit = world.SweepCapsule(pos, R, HH, { 5.0f * dt, -0.01f });
            pos = hit.position;
        }
        CHECK(pos.x > 5.0f, "capsule passes through trigger box");
    }
}
