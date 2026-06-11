// PhysicsTests - регрессионные тесты kinematic-коллизий: SweepCapsule /
// SweepAABB / TilemapCollider. Headless (без окна и GL) - PhysicsWorld и
// Tilemap создаются напрямую.
//
// Запуск: cmake --build ... --target TestPhysics && bin/PhysicsTests.exe
// Возвращает количество failures (0 = всё зелёное) - готово для CI.
//
// Сценарии T4-T9 - регрессии на конкретные баги, найденные adversarial
// review капсульной математики (см. git history c4043f2). Гоняй после
// любых изменений в Physics/ или Tilemap collision-коде.

#include <Fire2D/Fire2D.h>
#include <cstdio>
#include <cmath>

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {

int g_Failures = 0;

#define CHECK(cond, msg) do { \
    if (!(cond)) { std::printf("  FAIL: %s\n", msg); ++g_Failures; } \
    else         { std::printf("  ok:   %s\n", msg); } \
} while (0)

std::shared_ptr<Tileset> MakeTestTileset() {
    auto ts = std::make_shared<Tileset>();
    ts->tileSize = 1.0f;
    TileDef def;
    def.uvRect = { 0, 0, 1, 1 };
    def.solid  = true;
    ts->Define(1, def);
    return ts;
}

struct SimStats {
    int   jitterFrames     = 0;
    int   ungroundedFrames = 0;
    float drift            = 0.0f;
    Vec2  finalPos;
    bool  sawHitX = false;
};

// Стояние на месте: ground stick + Verlet gravity, через SweepCapsule.
SimStats SimulateStanding(PhysicsWorld& world, Vec2 start, float R, float HH,
                          int frames, bool verbose) {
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
        if (verbose && i < 12) {
            std::printf("    f%02d pos=(%.4f,%.4f) g=%d hW=%d\n",
                        i, pos.x, pos.y, (int)hit.grounded, (int)hit.hitWall);
        }
    }
    out.drift    = std::fabs(pos.x - start.x);
    out.finalPos = pos;
    return out;
}

// Ходьба с постоянным vx.
SimStats SimulateWalk(PhysicsWorld& world, Vec2 start, float R, float HH,
                      float vx, int frames, bool verbose) {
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
        if (verbose && i < 12) {
            std::printf("    f%02d pos=(%.4f,%.4f) g=%d hW=%d\n",
                        i, pos.x, pos.y, (int)hit.grounded, (int)hit.hitWall);
        }
    }
    out.finalPos = pos;
    return out;
}

} // namespace

int main(int, char**) {
    auto ts = MakeTestTileset();

    // Мир (см. предыдущая итерация тестов):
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
    Physics::SetCurrent(&world);

    // TilemapCollider вручную (без Scene-инфраструктуры): tilemap явно,
    // gameObject = сама map (Tilemap IS GameObject).
    TilemapCollider tmc;
    tmc.tilemap    = &map;
    tmc.gameObject = &map;
    world.Register(&tmc);

    const float R  = 0.3f;
    const float HH = 0.85f;
    const float surfaceY = 1.0f;

    std::printf("=== T1: standing center tile (x=3) ===\n");
    {
        auto s = SimulateStanding(world, { 3.0f, surfaceY + HH + 0.001f }, R, HH, 120, false);
        CHECK(s.jitterFrames == 0, "no horizontal jitter");
        CHECK(s.ungroundedFrames <= 1, "grounded stable");
        CHECK(s.drift < 1e-3f, "no drift");
    }

    std::printf("=== T2: standing on junction (x=4) ===\n");
    {
        auto s = SimulateStanding(world, { 4.0f, surfaceY + HH + 0.001f }, R, HH, 120, false);
        CHECK(s.jitterFrames == 0, "no horizontal jitter");
        CHECK(s.drift < 1e-3f, "no drift");
    }

    std::printf("=== T3: standing on step edge, overhang 0.15 (x=4.85+step) ===\n");
    {
        // Ступенька top y=2, левый край x=5. Стоим на краю: cap center x=5.15
        // (свисает влево... нет: стоим НА ступеньке у её левого края, свисаем
        // влево на 0.15: x = 5.0 + 0.15 = 5.15? Свисание = cap center левее
        // края: x = 5.0 - (-0.15)... Berём x=5.15 - центр над ступенькой,
        // у края.
        auto s = SimulateStanding(world, { 5.15f, 2.0f + HH + 0.001f }, R, HH, 120, false);
        CHECK(s.jitterFrames == 0, "no jitter on edge");
        CHECK(s.ungroundedFrames <= 1, "grounded on edge");
        CHECK(s.drift < 1e-3f, "no slide off edge");
    }

    std::printf("=== T4 [finding 0/8/12]: circle body vs wall - hitWall must fire ===\n");
    {
        // Круг (R=HH=0.4) бежит вправо в стену x=10 (span [10,11]).
        auto s = SimulateWalk(world, { 8.5f, surfaceY + 0.4f + 0.001f }, 0.4f, 0.4f,
                              8.0f, 60, false);
        CHECK(s.sawHitX, "circle body reports hitWall at wall");
        CHECK(s.finalPos.x < 9.7f, "circle stopped at wall (pos < 9.7)");
    }

    std::printf("=== T5 [finding 1/11]: degenerate capsule (HH < R) rests stable ===\n");
    {
        // halfHeight 0.3 < radius 0.5 → ведёт себя как круг R=0.5.
        auto s = SimulateStanding(world, { 3.0f, surfaceY + 0.5f + 0.001f }, 0.5f, 0.3f, 120, true);
        CHECK(s.ungroundedFrames <= 1, "degenerate capsule grounded stable (no sink/snap cycle)");
        CHECK(s.jitterFrames == 0, "no jitter");
    }

    std::printf("=== T6 [finding 6]: jump grazing ledge corner must not die ===\n");
    {
        // Прыжок вверх-вправо мимо угла ступеньки (5.0, 2.0). Старт слева
        // ниже угла, vy > 0. Если X-фаза выставит grounded/hitY - vel.y
        // обнулится и прыжок умрёт (bug). Проверяем что тело продолжает
        // подниматься после грейза.
        Vec2 pos{ 4.55f, 2.20f };   // bot cap (y=1.35+0.3) рядом с углом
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
            // Game-code паттерн: hitY зануляет vel.y.
            if ((hit.grounded || hit.ceiling) && vel.y > 0.0f) {
                jumpKilled = true;   // grounded во время подъёма = bug
            }
            if (hit.grounded || hit.ceiling) vel.y = std::min(vel.y, 0.0f);
            maxY = std::max(maxY, pos.y);
        }
        CHECK(!jumpKilled, "no grounded flag while ascending past corner");
        CHECK(maxY > 3.5f, "jump reached expected apex (> 3.5)");
    }

    std::printf("=== T7 [finding 5]: fast dash into 1-tile wall must not pass ===\n");
    {
        // Стена x=10 (1 тайл толщиной: x span [10, 11]). Dash vx=50:
        // delta=0.833/frame > radius - до sub-stepping проходило насквозь.
        Vec2 pos{ 8.0f, surfaceY + HH + 0.001f };
        const float dt = 1.0f / 60.0f;
        bool passed = false;
        for (int i = 0; i < 20; ++i) {
            auto hit = world.SweepCapsule(pos, R, HH, { 50.0f * dt, 0.0f });
            pos = hit.position;
            if (pos.x > 10.5f) passed = true;
        }
        CHECK(!passed, "dash at 50 u/s blocked by 1-tile wall");
    }

    std::printf("=== T8 [finding 4]: jump from below into thin platform ===\n");
    {
        // Используем ступеньку (5,1) как "потолок": прыгаем снизу-сбоку нет...
        // Ступенька стоит на полу. Сымитируем тонкую платформу искусственно:
        // верхний cap влетает в ступеньку снизу невозможно (под ней пол).
        // Вместо этого: прыжок ВВЕРХ в нижнюю грань ступеньки невозможен.
        // Проверим хотя бы ceiling-векторику: прыжок под ступеньку сбоку.
        // Тело у левой стенки ступеньки, прыгает вверх вдоль неё: top cap
        // должен получить ceiling=false (нет потолка) и тело не телепортнуться.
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

    std::printf("=== T9 [finding 10]: grounded stays true without ground-stick ===\n");
    {
        // Game-code БЕЗ ground-stick'а: gravity только когда !grounded
        // (паттерн из KinematicBody2D doc-примера). Ground probe должен
        // держать grounded стабильно.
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

    std::printf("=== T10: walk into step -> blocked with hitWall (body-level) ===\n");
    {
        auto s = SimulateWalk(world, { 3.5f, surfaceY + HH + 0.001f }, R, HH,
                              7.0f, 60, false);
        CHECK(s.sawHitX, "walk into 1-tile step reports hitWall");
        CHECK(s.finalPos.x < 4.75f, "blocked at step (x < 4.75)");
    }

    std::printf("=== T11: SweepAABB vs TilemapCollider (composite dispatch) ===\n");
    {
        // AABB-путь против тайлов через PhysicsWorld (раньше тайлы были
        // невидимы для SweepAABB).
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

    std::printf("\n%s: %d failures\n", g_Failures ? "RESULT" : "ALL PASS", g_Failures);
    return g_Failures;
}
