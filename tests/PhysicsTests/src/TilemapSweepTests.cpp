// Capsule/AABB sweep против tile grid (TilemapCollider + PhysicsWorld).
// T4-T9 - регрессии на баги adversarial review (см. git history c4043f2).

#include "TestUtil.h"

using namespace Fire2D;
using namespace Fire2D::Math;
using TestUtil::MakeSolidTileset;

namespace {

struct SimStats {
    int   jitterFrames     = 0;
    int   ungroundedFrames = 0;
    float drift            = 0.0f;
    Vec2  finalPos;
    bool  sawHitX = false;
};

// Стояние на месте: ground stick + Verlet gravity, через SweepCapsule.
SimStats SimulateStanding(PhysicsWorld& world, Vec2 start, float R, float HH,
                          int frames) {
    SimStats out;
    Vec2 pos = start;
    Vec2 vel{ 0, 0 };
    bool grounded = false;
    const float dt = 1.0f / 60.0f;
    constexpr float g = 25.0f;

    for (int i = 0; i < frames; ++i) {
        if (grounded && vel.y <= 0.0f) vel.y = -2.0f;
        Vec2 delta{ vel.x * dt, vel.y * dt - 0.5f * g * dt * dt };
        vel.y -= g * dt;
        if (vel.y < -30.0f) vel.y = -30.0f;

        const float prevX = pos.x;
        auto hit = world.SweepCapsule(pos, R, HH, delta);
        pos = hit.position;
        if (hit.hitWall) { vel.x = 0; out.sawHitX = true; }
        if (hit.grounded || hit.ceiling) vel.y = 0;
        grounded = hit.grounded;

        if (std::fabs(pos.x - prevX) > 1e-4f) out.jitterFrames++;
        if (!grounded) out.ungroundedFrames++;
    }
    out.drift    = std::fabs(pos.x - start.x);
    out.finalPos = pos;
    return out;
}

// Ходьба с постоянным vx.
SimStats SimulateWalk(PhysicsWorld& world, Vec2 start, float R, float HH,
                      float vx, int frames) {
    SimStats out;
    Vec2 pos = start;
    Vec2 vel{ 0, 0 };
    bool grounded = false;
    const float dt = 1.0f / 60.0f;
    constexpr float g = 25.0f;

    for (int i = 0; i < frames; ++i) {
        vel.x = vx;
        if (grounded && vel.y <= 0.0f) vel.y = -2.0f;
        Vec2 delta{ vel.x * dt, vel.y * dt - 0.5f * g * dt * dt };
        vel.y -= g * dt;

        auto hit = world.SweepCapsule(pos, R, HH, delta);
        pos = hit.position;
        if (hit.hitWall) out.sawHitX = true;
        if (hit.grounded || hit.ceiling) vel.y = 0;
        grounded = hit.grounded;
        if (!grounded) out.ungroundedFrames++;
    }
    out.finalPos = pos;
    return out;
}

} // namespace

void RunTilemapSweepTests() {
    auto ts = MakeSolidTileset();

    // Мир:
    //   y=4..2: стены x=0, x=10
    //   y=1:    стена x=0, ступенька x=5, стена x=10
    //   y=0:    пол сплошной
    // floor top = 1.0; step span x[5,6] y[1,2], top = 2.0
    Tilemap map(ts);
    map.LoadFromGrid({
        {1,0,0,0,0,0,0,0,0,0,1},
        {1,0,0,0,0,0,0,0,0,0,1},
        {1,0,0,0,0,0,0,0,0,0,1},
        {1,0,0,0,0,1,0,0,0,0,1},
        {1,1,1,1,1,1,1,1,1,1,1},
    });

    PhysicsWorld world;
    TilemapCollider tmc;
    tmc.tilemap    = &map;
    tmc.gameObject = &map;
    world.Register(&tmc);

    const float R  = 0.3f;
    const float HH = 0.85f;
    const float surfaceY = 1.0f;

    std::printf("=== TilemapSweep T1: standing center tile ===\n");
    {
        auto s = SimulateStanding(world, { 3.0f, surfaceY + HH + 0.001f }, R, HH, 120);
        CHECK(s.jitterFrames == 0, "no horizontal jitter");
        CHECK(s.ungroundedFrames <= 1, "grounded stable");
        CHECK(s.drift < 1e-3f, "no drift");
    }

    std::printf("=== TilemapSweep T2: standing on junction ===\n");
    {
        auto s = SimulateStanding(world, { 4.0f, surfaceY + HH + 0.001f }, R, HH, 120);
        CHECK(s.jitterFrames == 0, "no horizontal jitter");
        CHECK(s.drift < 1e-3f, "no drift");
    }

    std::printf("=== TilemapSweep T3: standing on step edge (overhang 0.15) ===\n");
    {
        auto s = SimulateStanding(world, { 5.15f, 2.0f + HH + 0.001f }, R, HH, 120);
        CHECK(s.jitterFrames == 0, "no jitter on edge");
        CHECK(s.ungroundedFrames <= 1, "grounded on edge");
        CHECK(s.drift < 1e-3f, "no slide off edge");
    }

    std::printf("=== TilemapSweep T4 [c4043f2]: circle body vs wall -> hitWall ===\n");
    {
        auto s = SimulateWalk(world, { 8.5f, surfaceY + 0.4f + 0.001f }, 0.4f, 0.4f,
                              8.0f, 60);
        CHECK(s.sawHitX, "circle body reports hitWall at wall");
        CHECK(s.finalPos.x < 9.7f, "circle stopped at wall");
    }

    std::printf("=== TilemapSweep T5 [c4043f2]: degenerate capsule rests stable ===\n");
    {
        auto s = SimulateStanding(world, { 3.0f, surfaceY + 0.5f + 0.001f }, 0.5f, 0.3f, 120);
        CHECK(s.ungroundedFrames <= 1, "degenerate capsule grounded (no sink/snap)");
        CHECK(s.jitterFrames == 0, "no jitter");
    }

    std::printf("=== TilemapSweep T6 [c4043f2]: jump grazing ledge corner ===\n");
    {
        Vec2 pos{ 4.55f, 2.20f };
        Vec2 vel{ 5.6f, 10.0f };
        const float dt = 1.0f / 60.0f;
        constexpr float g = 25.0f;
        float maxY = pos.y;
        bool jumpKilled = false;
        for (int i = 0; i < 30; ++i) {
            Vec2 delta{ vel.x * dt, vel.y * dt - 0.5f * g * dt * dt };
            vel.y -= g * dt;
            auto hit = world.SweepCapsule(pos, R, HH, delta);
            pos = hit.position;
            if (hit.hitWall) vel.x = 0;
            if ((hit.grounded || hit.ceiling) && vel.y > 0.0f) jumpKilled = true;
            if (hit.grounded || hit.ceiling) vel.y = std::min(vel.y, 0.0f);
            maxY = std::max(maxY, pos.y);
        }
        CHECK(!jumpKilled, "no grounded flag while ascending past corner");
        CHECK(maxY > 3.5f, "jump reached expected apex");
    }

    std::printf("=== TilemapSweep T7 [c4043f2]: 50 u/s dash blocked by 1-tile wall ===\n");
    {
        Vec2 pos{ 8.0f, surfaceY + HH + 0.001f };
        const float dt = 1.0f / 60.0f;
        bool passed = false;
        for (int i = 0; i < 20; ++i) {
            auto hit = world.SweepCapsule(pos, R, HH, { 50.0f * dt, 0.0f });
            pos = hit.position;
            if (pos.x > 10.5f) passed = true;
        }
        CHECK(!passed, "dash at 50 u/s blocked");
    }

    std::printf("=== TilemapSweep T8 [c4043f2]: vertical jump next to step ===\n");
    {
        Vec2 pos{ 4.55f, surfaceY + HH };
        Vec2 vel{ 0.0f, 14.0f };
        const float dt = 1.0f / 60.0f;
        constexpr float g = 25.0f;
        bool teleported = false;
        for (int i = 0; i < 30; ++i) {
            Vec2 prev = pos;
            Vec2 delta{ 0.0f, vel.y * dt - 0.5f * g * dt * dt };
            vel.y -= g * dt;
            auto hit = world.SweepCapsule(pos, R, HH, delta);
            pos = hit.position;
            if (std::fabs(pos.x - prev.x) > 0.5f) teleported = true;
            if (hit.grounded) vel.y = 0;
        }
        CHECK(!teleported, "no sideways teleport while jumping next to step");
    }

    std::printf("=== TilemapSweep T9 [c4043f2]: grounded without ground-stick ===\n");
    {
        Vec2 pos{ 3.0f, surfaceY + HH + 0.001f };
        Vec2 vel{ 0, 0 };
        bool grounded = false;
        const float dt = 1.0f / 60.0f;
        int flickers = 0;
        bool prevGrounded = false;
        for (int i = 0; i < 120; ++i) {
            if (!grounded) vel.y -= 25.0f * dt;
            else            vel.y = 0.0f;
            auto hit = world.SweepCapsule(pos, R, HH, { 0.0f, vel.y * dt });
            pos = hit.position;
            if (hit.grounded || hit.ceiling) vel.y = 0;
            grounded = hit.grounded;
            if (i > 5 && prevGrounded && !grounded) flickers++;
            prevGrounded = grounded;
        }
        CHECK(flickers == 0, "no grounded flicker without ground-stick");
    }

    std::printf("=== TilemapSweep T10: walk into step -> hitWall ===\n");
    {
        auto s = SimulateWalk(world, { 3.5f, surfaceY + HH + 0.001f }, R, HH,
                              7.0f, 60);
        CHECK(s.sawHitX, "walk into 1-tile step reports hitWall");
        CHECK(s.finalPos.x < 4.75f, "blocked at step");
    }

    std::printf("=== TilemapSweep T11: SweepAABB vs TilemapCollider ===\n");
    {
        Vec2 pos{ 3.0f, surfaceY + 0.45f + 0.001f };
        const float dt = 1.0f / 60.0f;
        bool groundedSeen = false;
        for (int i = 0; i < 30; ++i) {
            auto hit = world.SweepAABB(pos, { 0.45f, 0.45f }, { 0.0f, -2.0f * dt });
            pos = hit.position;
            if (hit.grounded) groundedSeen = true;
        }
        CHECK(groundedSeen, "SweepAABB sees tilemap floor");
        CHECK(std::fabs(pos.y - (surfaceY + 0.45f)) < 0.01f, "AABB rests on floor");
    }
}
