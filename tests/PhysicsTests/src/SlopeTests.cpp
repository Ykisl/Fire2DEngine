// Tilemap slopes (TileShape::Slope*): стояние/ходьба/стыки/спуск/22.5°.
// Проверяется через PhysicsWorld::SweepCapsule + TilemapCollider (единый
// путь) и SweepAABB.

#include "TestUtil.h"

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {

// Tileset: id 1 = box, 2 = slope upRight 45°, 3 = slope upLeft 45°,
// 4 = upRightLow 22.5°, 5 = upRightHigh 22.5°.
std::shared_ptr<Tileset> MakeSlopeTileset() {
    auto ts = std::make_shared<Tileset>();
    ts->tileSize = 1.0f;
    auto def = [&](TileId id, TileShape shape) {
        TileDef d;
        d.uvRect = { 0, 0, 1, 1 };
        d.solid  = true;
        d.shape  = shape;
        ts->Define(id, d);
    };
    def(1, TileShape::Box);
    def(2, TileShape::SlopeUpRight);
    def(3, TileShape::SlopeUpLeft);
    def(4, TileShape::SlopeUpRightLow);
    def(5, TileShape::SlopeUpRightHigh);
    return ts;
}

struct WalkStats {
    Vec2  finalPos;
    int   ungroundedFrames = 0;
    int   wallFrames       = 0;
    float maxX = -1e9f, minX = 1e9f;
};

// Ходьба с постоянным vx + floor snap (как KinematicBody2D с дефолтами).
WalkStats SimulateWalk(PhysicsWorld& world, Vec2 start, float R, float HH,
                       float vx, int frames, float snapLen = 0.4f) {
    WalkStats out;
    Vec2 pos = start;
    Vec2 vel{ 0, 0 };
    bool grounded = false;
    const float dt = 1.0f / 60.0f;
    constexpr float g = 25.0f;

    for (int i = 0; i < frames; ++i) {
        vel.x = vx;
        if (!grounded) vel.y -= g * dt;
        else           vel.y = 0.0f;
        const float snap = grounded ? snapLen : 0.0f;
        auto hit = world.SweepCapsule(pos, R, HH, vel * dt, nullptr, false, snap);
        pos = hit.position;
        if (hit.hitWall) out.wallFrames++;
        if (hit.grounded || hit.ceiling) vel.y = 0;
        grounded = hit.grounded;
        if (i > 5 && !grounded) out.ungroundedFrames++;
        out.maxX = std::max(out.maxX, pos.x);
        out.minX = std::min(out.minX, pos.x);
    }
    out.finalPos = pos;
    return out;
}

} // namespace

void RunSlopeTests() {
    auto ts = MakeSlopeTileset();

    // Лестница 45° вправо-вверх:
    //   y=2:  . . . . . . S P P P     S=(6,2) upRight, P=plato (7..9,2)
    //   y=1:  . . . . . S F F F F     S=(5,1) upRight, F=fill
    //   y=0:  B B B B B B B B B B     пол, top = 1.0
    Tilemap map(ts);
    map.LoadFromGrid({
        {0,0,0,0,0,0,0,0,0,1},
        {0,0,0,0,0,0,2,1,1,1},
        {0,0,0,0,0,2,1,1,1,1},
        {1,1,1,1,1,1,1,1,1,1},
    });

    PhysicsWorld world;
    TilemapCollider tmc;
    tmc.tilemap    = &map;
    tmc.gameObject = &map;
    world.Register(&tmc);

    const float R  = 0.3f;
    const float HH = 0.85f;
    const float dt = 1.0f / 60.0f;

    std::printf("=== Slope S1: standing mid-45-degree slope ===\n");
    {
        // Slope (5,1): поверхность y = x - 4.0 (от (5,1) к (6,2)).
        // Точка x=5.5: surface 1.5. Капсула: bot cap касается склона.
        Vec2 pos{ 5.5f, 1.5f + HH + 0.3f };
        Vec2 vel{ 0, 0 };
        bool grounded = false;
        int groundedFrames = 0;
        float driftX = 0.0f;
        const float startX = pos.x;
        for (int i = 0; i < 120; ++i) {
            if (!grounded) vel.y -= 25.0f * dt;
            else           vel.y = 0.0f;
            auto hit = world.SweepCapsule(pos, R, HH, { 0.0f, vel.y * dt },
                                           nullptr, false,
                                           grounded ? 0.2f : 0.0f);
            pos = hit.position;
            if (hit.grounded) vel.y = 0;
            grounded = hit.grounded;
            if (i > 40 && grounded) groundedFrames++;
            driftX = std::fabs(pos.x - startX);
        }
        CHECK(groundedFrames > 70, "grounded stable on 45-degree slope");
        CHECK(driftX < 0.01f, "no horizontal slide while standing on slope");
    }

    std::printf("=== Slope S2: walk up 45-degree stairs to plateau ===\n");
    {
        // Старт на полу, ходьба вправо: пол → slope(5,1) → slope(6,2) → плато.
        auto s = SimulateWalk(world, { 2.0f, 1.0f + HH }, R, HH, 4.0f, 150);
        CHECK(s.finalPos.x > 7.5f, "progressed past both slopes onto plateau");
        CHECK(std::fabs(s.finalPos.y - (3.0f + HH)) < 0.12f, "final height = plateau top");
        CHECK(s.ungroundedFrames <= 5, "grounded held during ascent");
    }

    std::printf("=== Slope S3: walk down 45-degree stairs (descent + snap) ===\n");
    {
        // Старт на плато, ходьба влево вниз по склонам на пол.
        auto s = SimulateWalk(world, { 8.0f, 3.0f + HH }, R, HH, -4.0f, 90);
        CHECK(s.finalPos.x < 3.0f, "descended past slopes onto floor");
        CHECK(std::fabs(s.finalPos.y - (1.0f + HH)) < 0.12f, "final height = floor top");
        CHECK(s.ungroundedFrames <= 5, "floor snap held grounded during descent");
    }

    std::printf("=== Slope S4: approach slope foot from floor - no repel ===\n");
    {
        // Тело стоит на полу вплотную к подножию (5.0, 1.0). Не должно
        // отталкиваться от носика склона.
        Vec2 pos{ 4.5f, 1.0f + HH };
        Vec2 vel{ 0, 0 };
        bool grounded = false;
        const float startX = pos.x;
        for (int i = 0; i < 90; ++i) {
            if (!grounded) vel.y -= 25.0f * dt;
            else           vel.y = 0.0f;
            auto hit = world.SweepCapsule(pos, R, HH, { 0.0f, vel.y * dt },
                                           nullptr, false,
                                           grounded ? 0.2f : 0.0f);
            pos = hit.position;
            if (hit.grounded) vel.y = 0;
            grounded = hit.grounded;
        }
        CHECK(std::fabs(pos.x - startX) < 0.01f, "no repel standing at slope foot");
        CHECK(grounded, "grounded at slope foot");
    }

    std::printf("=== Slope S4b: standing at slope-top/plateau joint - no bounce ===\n");
    {
        // Регрессия: тело на стыке вершина-склона|плато (или чуть свисая над
        // склоном) вечно подпрыгивало: (1) body-rect ловил фантомный контакт
        // от ПРОДОЛЖЕННОЙ плоскости склона за тайлом, (2) corner плато
        // превращался в "вертикальный пол tile-top уровня" для тела над
        // склоном. Проверяем стояние в нескольких точках вокруг стыка (7,3).
        for (float startX : { 6.8f, 6.95f, 7.05f, 7.3f }) {
            Vec2 pos{ startX, 3.0f + HH + 0.01f };
            Vec2 vel{ 0, 0 };
            bool grounded = false;
            int bounces = 0;
            for (int i = 0; i < 240; ++i) {
                if (grounded) vel.y = -2.0f;            // ground stick (demo)
                else          vel.y -= 25.0f * dt;       // gravity
                const float prevY = pos.y;
                auto hit = world.SweepCapsule(pos, R, HH, { 0.0f, vel.y * dt },
                                               nullptr, false,
                                               grounded ? 0.4f : 0.0f);
                pos = hit.position;
                if (hit.grounded || hit.ceiling) vel.y = 0;
                grounded = hit.grounded;
                if (i > 50 && std::fabs(pos.y - prevY) > 0.003f) bounces++;
            }
            char msg[96];
            std::snprintf(msg, sizeof(msg),
                          "no bounce at joint x=%.2f (bounces=%d)", startX, bounces);
            CHECK(bounces == 0 && grounded, msg);
        }
    }

    std::printf("=== Slope S5: jump while on slope - apex reached, lands back ===\n");
    {
        Vec2 pos{ 5.5f, 1.5f + HH + 0.01f };
        Vec2 vel{ 0.0f, 10.0f };
        bool grounded = false;
        float maxY = pos.y;
        bool jumpKilled = false;
        for (int i = 0; i < 120; ++i) {
            Vec2 delta{ 0.0f, vel.y * dt - 0.5f * 25.0f * dt * dt };
            vel.y -= 25.0f * dt;
            auto hit = world.SweepCapsule(pos, R, HH, delta);
            pos = hit.position;
            if ((hit.grounded || hit.ceiling) && vel.y > 1.0f) jumpKilled = true;
            if (hit.grounded || hit.ceiling) vel.y = std::min(vel.y, 0.0f);
            grounded = hit.grounded;
            maxY = std::max(maxY, pos.y);
        }
        CHECK(!jumpKilled, "jump from slope not killed by phantom grounded");
        CHECK(maxY > pos.y + 1.0f, "jump reached real apex");
        CHECK(grounded, "landed back on slope");
    }

    std::printf("=== Slope S6: SweepAABB walks up the slope ===\n");
    {
        Vec2 pos{ 2.0f, 1.0f + 0.45f };
        Vec2 vel{ 3.0f, 0.0f };
        bool sawWall = false;
        for (int i = 0; i < 240; ++i) {
            if (vel.y > -10.0f) vel.y -= 25.0f * dt;
            auto hit = world.SweepAABB(pos, { 0.45f, 0.45f }, vel * dt);
            pos = hit.position;
            // Стена в конце карты (x=9) - легальный wall; следим только
            // за склонами/стыками до неё.
            if (hit.hitWall && pos.x < 8.0f) sawWall = true;
            if (hit.grounded || hit.ceiling) vel.y = 0;
        }
        CHECK(pos.x > 7.0f, "AABB progressed up the tile slope");
        CHECK(pos.y > 3.0f, "AABB gained height on tile slope");
        CHECK(!sawWall, "AABB not wall-stopped at slope tile joints");
    }

    std::printf("=== Slope S7: upLeft mirror - walk up leftwards ===\n");
    {
        // Зеркальная лестница:
        //   y=2: P P P S . . .     S=(3,2) upLeft
        //   y=1: F F F F S . .     S=(4,1) upLeft
        //   y=0: B B B B B B B
        Tilemap mapL(ts);
        mapL.LoadFromGrid({
            {1,0,0,0,0,0,0},
            {1,1,1,3,0,0,0},
            {1,1,1,1,3,0,0},
            {1,1,1,1,1,1,1},
        });
        PhysicsWorld worldL;
        TilemapCollider tmcL;
        tmcL.tilemap    = &mapL;
        tmcL.gameObject = &mapL;
        worldL.Register(&tmcL);

        auto s = SimulateWalk(worldL, { 6.0f, 1.0f + HH }, R, HH, -4.0f, 150);
        CHECK(s.finalPos.x < 2.5f, "upLeft: progressed onto plateau");
        CHECK(std::fabs(s.finalPos.y - (3.0f + HH)) < 0.12f, "upLeft: plateau height");
    }

    std::printf("=== Slope S8: 22.5-degree Low+High pair continuity ===\n");
    {
        //   y=1: . . . L H B B     L=(3,1) Low (1.0->1.5), H=(4,1) High (1.5->2.0)
        //   y=0: B B B B B B B
        Tilemap map22(ts);
        map22.LoadFromGrid({
            {0,0,0,0,0,0,1},
            {0,0,0,4,5,1,1},
            {1,1,1,1,1,1,1},
        });
        PhysicsWorld world22;
        TilemapCollider tmc22;
        tmc22.tilemap    = &map22;
        tmc22.gameObject = &map22;
        world22.Register(&tmc22);

        auto s = SimulateWalk(world22, { 1.0f, 1.0f + HH }, R, HH, 4.0f, 120);
        CHECK(s.finalPos.x > 5.3f, "22.5: progressed across Low+High onto plateau");
        CHECK(std::fabs(s.finalPos.y - (2.0f + HH)) < 0.12f, "22.5: plateau height");
        CHECK(s.ungroundedFrames <= 5, "22.5: grounded held");
    }

    // --- Freestanding-склоны (exposed задняя грань / низ) -------------------
    // Рампа, обрывающаяся в пропасть: slope (2,1), сосед (3,1) ПУСТ.
    //   y=1: . . S . . .     S=(2,1) upRight, высокая грань x=3 exposed
    //   y=0: B B B B B B     пол, top = 1.0
    Tilemap mapFree(ts);
    mapFree.LoadFromGrid({
        {0,0,2,0,0,0},
        {1,1,1,1,1,1},
    });
    PhysicsWorld worldFree;
    TilemapCollider tmcFree;
    tmcFree.tilemap    = &mapFree;
    tmcFree.gameObject = &mapFree;
    worldFree.Register(&tmcFree);

    std::printf("=== Slope S9: capsule vs exposed slope back face - wall, not catapult ===\n");
    {
        // Тело на полу справа идёт влево в заднюю (вертикальную) грань рампы.
        // Раньше: фантомный half-plane контакт (pen > radius) + вертикализация
        // катапультировали тело на вершину, hitWall не ставился вообще.
        Vec2 pos{ 4.0f, 1.0f + HH };
        Vec2 vel{ 0, 0 };
        bool grounded = false;
        bool sawWall = false;
        float maxY = pos.y;
        for (int i = 0; i < 120; ++i) {
            vel.x = -3.0f;
            if (!grounded) vel.y -= 25.0f * dt;
            else           vel.y = 0.0f;
            auto hit = worldFree.SweepCapsule(pos, R, HH, vel * dt, nullptr, false,
                                              grounded ? 0.4f : 0.0f);
            pos = hit.position;
            if (hit.hitWall) { sawWall = true; vel.x = 0; }
            if (hit.grounded || hit.ceiling) vel.y = 0;
            grounded = hit.grounded;
            maxY = std::max(maxY, pos.y);
        }
        CHECK(sawWall, "back face reported as wall");
        CHECK(pos.x >= 3.0f + R - 0.05f, "stopped at the back face plane");
        CHECK(maxY < 1.0f + HH + 0.15f, "no vertical catapult at back face");
    }

    std::printf("=== Slope S10: capsule jumps under floating slope - ceiling bonk ===\n");
    {
        //   y=3: . S . .   floating upRight (1,3), низ на y=3
        //   y=0: B B B B
        Tilemap mapFloat(ts);
        mapFloat.LoadFromGrid({
            {0,2,0,0},
            {0,0,0,0},
            {0,0,0,0},
            {1,1,1,1},
        });
        PhysicsWorld worldFloat;
        TilemapCollider tmcF;
        tmcF.tilemap    = &mapFloat;
        tmcF.gameObject = &mapFloat;
        worldFloat.Register(&tmcF);

        Vec2 pos{ 1.5f, 1.0f + HH };
        Vec2 vel{ 0.0f, 10.0f };
        bool sawCeiling = false;
        float maxY = pos.y;
        for (int i = 0; i < 150; ++i) {
            Vec2 delta{ 0.0f, vel.y * dt - 0.5f * 25.0f * dt * dt };
            vel.y -= 25.0f * dt;
            auto hit = worldFloat.SweepCapsule(pos, R, HH, delta);
            pos = hit.position;
            if (hit.ceiling) { sawCeiling = true; vel.y = std::min(vel.y, 0.0f); }
            if (hit.grounded) vel.y = std::max(vel.y, 0.0f);
            maxY = std::max(maxY, pos.y);
        }
        // Голова (центр + HH) не должна пройти сквозь низ тайла (y=3).
        CHECK(sawCeiling, "floating slope underside reported ceiling");
        CHECK(maxY + HH < 3.0f + 0.05f, "head did not pass through slope underside");
        CHECK(std::fabs(pos.y - (1.0f + HH)) < 0.1f, "returned to the floor");
    }

    std::printf("=== Slope S11: AABB vs exposed back face - wall, not step-up ===\n");
    {
        Vec2 pos{ 4.0f, 1.0f + 0.45f };
        Vec2 vel{ -3.0f, 0.0f };
        bool sawWall = false;
        float maxY = pos.y;
        for (int i = 0; i < 120; ++i) {
            if (vel.y > -10.0f) vel.y -= 25.0f * dt;
            auto hit = worldFree.SweepAABB(pos, { 0.45f, 0.45f }, vel * dt);
            pos = hit.position;
            if (hit.hitWall) sawWall = true;
            if (hit.grounded || hit.ceiling) vel.y = 0;
            maxY = std::max(maxY, pos.y);
        }
        CHECK(sawWall, "AABB: back face reported as wall");
        CHECK(pos.x >= 3.0f + 0.45f - 0.05f, "AABB stopped at the back face");
        CHECK(maxY < 1.0f + 0.45f + 0.15f, "AABB not teleported onto the apex");
    }

    std::printf("=== Slope S12: AABB jumps under floating slope - ceiling ===\n");
    {
        Tilemap mapFloat(ts);
        mapFloat.LoadFromGrid({
            {0,2,0,0},
            {0,0,0,0},
            {0,0,0,0},
            {1,1,1,1},
        });
        PhysicsWorld worldFloat;
        TilemapCollider tmcF;
        tmcF.tilemap    = &mapFloat;
        tmcF.gameObject = &mapFloat;
        worldFloat.Register(&tmcF);

        Vec2 pos{ 1.5f, 1.0f + 0.45f };
        Vec2 vel{ 0.0f, 10.0f };
        bool sawCeiling = false;
        float maxY = pos.y;
        for (int i = 0; i < 150; ++i) {
            Vec2 delta{ 0.0f, vel.y * dt - 0.5f * 25.0f * dt * dt };
            vel.y -= 25.0f * dt;
            auto hit = worldFloat.SweepAABB(pos, { 0.45f, 0.45f }, delta);
            pos = hit.position;
            if (hit.ceiling) { sawCeiling = true; vel.y = std::min(vel.y, 0.0f); }
            if (hit.grounded) vel.y = std::max(vel.y, 0.0f);
            maxY = std::max(maxY, pos.y);
        }
        CHECK(sawCeiling, "AABB: floating slope underside reported ceiling");
        CHECK(maxY + 0.45f < 3.0f + 0.05f, "AABB top did not pass through underside");
    }

    std::printf("=== Slope S13: peak of two slopes - stable standing, no jitter ===\n");
    {
        //   y=1: . . R L . .    R=(2,1) upRight, L=(3,1) upLeft, пик в (3, 2)
        //   y=0: B B B B B B
        Tilemap mapPeak(ts);
        mapPeak.LoadFromGrid({
            {0,0,2,3,0,0},
            {1,1,1,1,1,1},
        });
        PhysicsWorld worldPeak;
        TilemapCollider tmcP;
        tmcP.tilemap    = &mapPeak;
        tmcP.gameObject = &mapPeak;
        worldPeak.Register(&tmcP);

        // Раньше corner-end coverage гасил вершину с ОБЕИХ сторон (сосед
        // solid) - дыра глубиной radius, тело дрожало каждый кадр.
        for (float startX : { 3.0f, 2.95f, 3.05f }) {
            Vec2 pos{ startX, 2.0f + HH + 0.01f };
            Vec2 vel{ 0, 0 };
            bool grounded = false;
            int bounces = 0;
            float driftX = 0.0f;
            for (int i = 0; i < 240; ++i) {
                if (grounded) vel.y = -2.0f;
                else          vel.y -= 25.0f * dt;
                const float prevY = pos.y;
                auto hit = worldPeak.SweepCapsule(pos, R, HH, { 0.0f, vel.y * dt },
                                                  nullptr, false,
                                                  grounded ? 0.4f : 0.0f);
                pos = hit.position;
                if (hit.grounded || hit.ceiling) vel.y = 0;
                grounded = hit.grounded;
                if (i > 50 && std::fabs(pos.y - prevY) > 0.003f) bounces++;
                driftX = std::fabs(pos.x - startX);
            }
            char msg[96];
            std::snprintf(msg, sizeof(msg),
                          "peak stable at x=%.2f (bounces=%d drift=%.3f)",
                          startX, bounces, driftX);
            CHECK(bounces == 0 && grounded && driftX < 0.05f, msg);
        }
    }

    std::printf("=== Slope S14: Low|45 junction cliff - wall stop, no pass-through ===\n");
    {
        //   y=1: . . L S . B    L=(2,1) upRightLow (1.0->1.5),
        //                       S=(3,1) upRight 45 (1.0->2.0) - стык с
        //                       обрывом 0.5 (правая грань Low exposed)
        //   y=0: B B B B B B
        Tilemap mapJ(ts);
        mapJ.LoadFromGrid({
            {0,0,4,2,0,1},
            {1,1,1,1,1,1},
        });
        PhysicsWorld worldJ;
        TilemapCollider tmcJ;
        tmcJ.tilemap    = &mapJ;
        tmcJ.gameObject = &mapJ;
        worldJ.Register(&tmcJ);

        // Спускаемся по 45-му влево к стыку: впереди обрыв Low-тайла (угол
        // (3,1.5) + правая грань 1.0..1.5). Раньше у обрыва не было контактов
        // вообще - тело проходило внутрь Low-тайла. Стоп здесь corner-grade
        // (45° поверхность держит cap выше грани - перпендикулярного face
        // contact'а нет, hitWall не обязан ставиться), поэтому проверяем
        // невозможность прохода + спокойное стояние, а не флаг.
        Vec2 pos{ 3.8f, 1.8f + HH + 0.01f };
        Vec2 vel{ 0, 0 };
        bool grounded = false;
        float minX = pos.x;
        int bounces = 0;
        for (int i = 0; i < 150; ++i) {
            vel.x = -2.5f;
            if (!grounded) vel.y -= 25.0f * dt;
            else           vel.y = 0.0f;
            const float prevY = pos.y;
            auto hit = worldJ.SweepCapsule(pos, R, HH, vel * dt, nullptr, false,
                                           grounded ? 0.4f : 0.0f);
            pos = hit.position;
            if (hit.hitWall) vel.x = 0;
            if (hit.grounded || hit.ceiling) vel.y = 0;
            grounded = hit.grounded;
            minX = std::min(minX, pos.x);
            if (i > 80 && std::fabs(pos.y - prevY) > 0.003f) bounces++;
        }
        // Допуск 0.08: равновесие грайнда об угол с sustained vx даёт
        // ~0.02 пенетрации в corner-дугу (sub-slop, физически ок).
        CHECK(minX >= 3.0f + R - 0.08f, "did not pass into the Low tile");
        CHECK(grounded && bounces == 0, "rests at the junction without jitter");
    }

    std::printf("=== Slope S15: landing on box corner next to low-joined slope ===\n");
    {
        //   y=2: . . B S . .   B=(2,2) box (top y=3), S=(3,2) upRightLow -
        //                      стык с mismatch'ем: поверхность Low на стыке
        //                      y=2.0, угол box'а (3,3) exposed
        //   y=0..1: колонна под box'ом
        Tilemap mapC(ts);
        mapC.LoadFromGrid({
            {0,0,1,4,0,0},
            {0,0,1,0,0,0},
            {1,1,1,1,1,1},
        });
        PhysicsWorld worldC;
        TilemapCollider tmcC;
        tmcC.tilemap    = &mapC;
        tmcC.gameObject = &mapC;
        worldC.Register(&tmcC);

        // Падаем на верхний правый угол box'а (3, 3) чуть правее угла.
        // Раньше corner-фильтр редиректил контакт на ДАЛЁКУЮ плоскость Low -
        // sd >= radius -> контакт пропадал -> тело проваливалось в угол и
        // выщёлкивалось вбок.
        Vec2 pos{ 3.04f, 3.0f + HH + 0.4f };
        Vec2 vel{ 0, 0 };
        bool grounded = false;
        const float startX = pos.x;
        for (int i = 0; i < 120; ++i) {
            if (!grounded) vel.y -= 25.0f * dt;
            else           vel.y = 0.0f;
            auto hit = worldC.SweepCapsule(pos, R, HH, { 0.0f, vel.y * dt },
                                           nullptr, false,
                                           grounded ? 0.4f : 0.0f);
            pos = hit.position;
            if (hit.grounded) vel.y = 0;
            grounded = hit.grounded;
        }
        CHECK(grounded, "landed on the exposed box corner");
        CHECK(std::fabs(pos.x - startX) < 0.08f, "no sideways ejection at corner");
        CHECK(pos.y > 3.0f + HH - 0.31f, "did not sink into the box corner");
    }

    std::printf("=== Slope S16: standalone High half-block low side - wall stop ===\n");
    {
        //   y=1: . . . H . .   H=(3,1) upRightHigh: левая грань 1.0..1.5
        //   y=0: B B B B B B
        Tilemap mapH(ts);
        mapH.LoadFromGrid({
            {0,0,0,5,0,0},
            {1,1,1,1,1,1},
        });
        PhysicsWorld worldH;
        TilemapCollider tmcH;
        tmcH.tilemap    = &mapH;
        tmcH.gameObject = &mapH;
        worldH.Register(&tmcH);

        // Идём вправо в левую (низкую, 0.5) грань полублока. Раньше у неё
        // не было генератора - тело перешагивало с 0.7-юнитным подбросом.
        Vec2 pos{ 1.5f, 1.0f + HH };
        Vec2 vel{ 0, 0 };
        bool grounded = false;
        bool sawWall = false;
        float maxY = pos.y;
        for (int i = 0; i < 120; ++i) {
            vel.x = 2.5f;
            if (!grounded) vel.y -= 25.0f * dt;
            else           vel.y = 0.0f;
            auto hit = worldH.SweepCapsule(pos, R, HH, vel * dt, nullptr, false,
                                           grounded ? 0.4f : 0.0f);
            pos = hit.position;
            if (hit.hitWall) { sawWall = true; vel.x = 0; }
            if (hit.grounded || hit.ceiling) vel.y = 0;
            grounded = hit.grounded;
            maxY = std::max(maxY, pos.y);
        }
        CHECK(sawWall, "High half-block low-side face reported as wall");
        CHECK(pos.x <= 3.0f - R + 0.06f, "stopped at the half-block face");
        CHECK(maxY < 1.0f + HH + 0.15f, "no pop over the half-block");
    }

    std::printf("=== Slope S17: overlap queries - no false positives beside slope ===\n");
    {
        // OverlapCircle/Box против freestanding рампы (mapFree): сбоку от
        // задней грани и под потолком плавающего склона пересечений НЕТ.
        // Раньше unbounded half-plane contact давал boolean-true.
        auto beside = worldFree.OverlapCircle({ 3.45f, 1.5f }, 0.3f);
        CHECK(beside.empty(), "OverlapCircle beside back face - empty");
        auto besideBox = worldFree.OverlapBox({ 3.6f, 1.5f }, { 0.5f, 0.5f });
        CHECK(besideBox.empty(), "OverlapBox beside back face - empty");
        auto onSurf = worldFree.OverlapCircle({ 2.5f, 1.6f }, 0.3f);
        CHECK(!onSurf.empty(), "OverlapCircle on slope surface - hit");
    }

    // --- Тонкий носик плавающего склона (подножие hL=0 над пустотой) -------
    //   y=3: . S . .   floating upRight (1,3), носик-угол в (1, 3)
    //   y=0: B B B B
    Tilemap mapTip(ts);
    mapTip.LoadFromGrid({
        {0,2,0,0},
        {0,0,0,0},
        {0,0,0,0},
        {1,1,1,1},
    });
    PhysicsWorld worldTip;
    TilemapCollider tmcTip;
    tmcTip.tilemap    = &mapTip;
    tmcTip.gameObject = &mapTip;
    worldTip.Register(&tmcTip);

    std::printf("=== Slope S18: thin tip pierces capsule mid-body - contact exists ===\n");
    {
        // Носик клина на оси капсулы между caps (caps выше/ниже угла) -
        // раньше НИ ОДИН генератор не давал контакта (pass-through).
        Contact cts[32];
        bool allHave = true;
        for (float x : { 1.05f, 1.10f, 1.15f, 1.20f }) {
            // Центр так, чтобы угол (1,3) был внутри body rect.
            const int n = mapTip.CollectCapsuleContacts({ x, 3.0f + 0.2f }, R, HH, cts, 32);
            if (n == 0) allHave = false;
        }
        CHECK(allHave, "tip-pierced capsule gets contacts (no silent pass-through)");
    }

    std::printf("=== Slope S19: diagonal jump at floating foot - no climb-on-top ===\n");
    {
        // Диагональный прыжок в носик: раньше тело проходило в клин без
        // контактов, ловило phantom grounded от graze ГОЛОВОЙ об поверхность
        // и катапультировалось НА плавающий склон сверху.
        // Свободный апекс прыжка: 1.85 + 11^2/50 = 4.27. Тело имеет право
        // подняться на него РЯДОМ со склоном (после wall-stop'а об носик),
        // но не выше (катапульта) и не встать НА плавающий склон.
        Vec2 pos{ 0.4f, 1.0f + HH };
        Vec2 vel{ 3.0f, 11.0f };
        bool grounded = false;
        int phantomGrounded = 0;
        int groundedOnTop = 0;
        float maxY = pos.y;
        for (int i = 0; i < 180; ++i) {
            Vec2 delta{ vel.x * dt, vel.y * dt - 0.5f * 25.0f * dt * dt };
            vel.y -= 25.0f * dt;
            auto hit = worldTip.SweepCapsule(pos, R, HH, delta, nullptr, false,
                                             grounded ? 0.4f : 0.0f);
            pos = hit.position;
            if (hit.hitWall) vel.x = 0;
            if (hit.ceiling) vel.y = std::min(vel.y, 0.0f);
            if (hit.grounded) vel.y = std::max(vel.y, 0.0f);
            grounded = hit.grounded;
            // grounded легален только на полу (feet y=1). Над полом опоры
            // в этой карте нет нигде, кроме верха плавающего склона.
            if (grounded && pos.y > 1.0f + HH + 0.2f) {
                if (pos.x > 0.9f && pos.x < 2.1f && pos.y > 3.5f) groundedOnTop++;
                else                                              phantomGrounded++;
            }
            maxY = std::max(maxY, pos.y);
        }
        CHECK(phantomGrounded == 0, "no phantom grounded mid-air at tip");
        CHECK(groundedOnTop == 0, "did not climb on top of floating slope");
        CHECK(maxY < 4.27f + 0.15f, "no catapult above free jump apex");
        CHECK(std::fabs(pos.y - (1.0f + HH)) < 0.1f, "returned to the floor");
    }

    std::printf("=== Slope S20: AABB foot-edge graze - no vertical teleport ===\n");
    {
        // Миллиметровый graze носика в воздухе: раньше floor-ось (vpen от
        // низа тела далеко под тайлом) телепортировала тело на 0.37 вверх
        // (или вниз с ceiling-флагом) вместо микро-выталкивания вбок.
        Vec2 pos{ 0.555f, 3.1f };
        float maxJump = 0.0f;
        for (int i = 0; i < 60; ++i) {
            const Vec2 prev = pos;
            auto hit = worldTip.SweepAABB(pos, { 0.45f, 0.45f }, { 0.6f * dt, 0.0f });
            pos = hit.position;
            maxJump = std::max(maxJump, std::fabs(pos.y - prev.y));
        }
        CHECK(maxJump < 0.05f, "no vertical teleport from foot-edge graze");
    }

    std::printf("=== Slope S21: snap is vertical - no lateral leak at junction ===\n");
    {
        // Ходьба ВПРАВО через стык Low|45 (спуск 0.5 у стыка): в snap-окне
        // лежит правая грань Low-тайла - её боковой push телепортировал
        // ходока на 0.9R вперёд за кадр. Snap обязан быть строго
        // вертикальным.
        Tilemap mapJ2(ts);
        mapJ2.LoadFromGrid({
            {0,0,4,2,0,1},
            {1,1,1,1,1,1},
        });
        PhysicsWorld worldJ2;
        TilemapCollider tmcJ2;
        tmcJ2.tilemap    = &mapJ2;
        tmcJ2.gameObject = &mapJ2;
        worldJ2.Register(&tmcJ2);

        Vec2 pos{ 2.2f, 1.1f + HH + 0.01f };
        Vec2 vel{ 0, 0 };
        bool grounded = false;
        float maxStepX = 0.0f;
        for (int i = 0; i < 150; ++i) {
            vel.x = 2.5f;
            if (!grounded) vel.y -= 25.0f * dt;
            else           vel.y = 0.0f;
            const float prevX = pos.x;
            auto hit = worldJ2.SweepCapsule(pos, R, HH, vel * dt, nullptr, false,
                                            grounded ? 0.4f : 0.0f);
            pos = hit.position;
            if (hit.hitWall) vel.x = 0;
            if (hit.grounded || hit.ceiling) vel.y = 0;
            grounded = hit.grounded;
            maxStepX = std::max(maxStepX, std::fabs(pos.x - prevX));
        }
        CHECK(maxStepX < 2.5f * dt + 0.02f, "no lateral snap leak crossing the junction");
        CHECK(pos.x > 4.2f, "crossed the junction and climbed the 45");
    }

    std::printf("=== Slope S22: floorNormal reports surface normal ===\n");
    {
        // Стоим на разных поверхностях основной карты (лестница 45):
        // ровный пол -> (0,1); 45-склон (5,1) -> (-0.707, 0.707).
        auto stand = [&](Vec2 start, float snapLen) {
            Vec2 pos = start;
            Vec2 vel{ 0, 0 };
            bool grounded = false;
            Vec2 fn{ 0, 0 };
            for (int i = 0; i < 90; ++i) {
                if (!grounded) vel.y -= 25.0f * dt;
                else           vel.y = 0.0f;
                auto hit = world.SweepCapsule(pos, R, HH, { 0.0f, vel.y * dt },
                                              nullptr, false,
                                              grounded ? snapLen : 0.0f);
                pos = hit.position;
                if (hit.grounded) { vel.y = 0; fn = hit.floorNormal; }
                grounded = hit.grounded;
            }
            return fn;
        };
        const Vec2 flat = stand({ 2.0f, 1.0f + HH + 0.01f }, 0.2f);
        CHECK(std::fabs(flat.x) < 0.05f && flat.y > 0.95f,
              "flat floor normal ~ (0, 1)");
        const Vec2 sl45 = stand({ 5.5f, 1.5f + HH + 0.01f }, 0.2f);
        CHECK(std::fabs(sl45.x + 0.7071f) < 0.05f && std::fabs(sl45.y - 0.7071f) < 0.05f,
              "45-slope floor normal ~ (-0.707, 0.707)");
    }

    std::printf("=== Slope S23: maxFloorAngle - slide on too-steep slope ===\n");
    {
        // 45-склон с maxFloorAngle = 30°: НЕ пол - тело сползает вниз без
        // grounded. Тот же склон с default 45° - стоится (S1). 22.5-склон
        // (26.6°) с теми же 30° - пол, стоится.
        const float maxAngle30 = 30.0f * 3.14159265f / 180.0f;
        {
            Vec2 pos{ 5.5f, 1.5f + HH + 0.01f };
            Vec2 vel{ 0, 0 };
            bool grounded = false;
            int groundedFrames = 0;
            const Vec2 start = pos;
            for (int i = 0; i < 120; ++i) {
                if (!grounded) vel.y -= 25.0f * dt;
                else           vel.y = 0.0f;
                auto hit = world.SweepCapsule(pos, R, HH, { 0.0f, vel.y * dt },
                                              nullptr, false, 0.0f, maxAngle30);
                pos = hit.position;
                if (hit.grounded) vel.y = 0;
                grounded = hit.grounded;
                // Считаем grounded только НА склоне (выше стоячей высоты
                // ровного пола) - съехав вниз, тело легально встаёт на пол.
                if (grounded && pos.y > 1.0f + HH + 0.05f) groundedFrames++;
            }
            CHECK(groundedFrames <= 3, "45-slope too steep for 30-degree limit");
            CHECK(pos.x < start.x - 0.5f && pos.y < start.y - 0.4f,
                  "body slid down the too-steep slope");
        }
        {
            // 22.5 карта из S8: стоим на Low-склоне с лимитом 30°.
            Tilemap map22(ts);
            map22.LoadFromGrid({
                {0,0,0,0,0,0,1},
                {0,0,0,4,5,1,1},
                {1,1,1,1,1,1,1},
            });
            PhysicsWorld world22;
            TilemapCollider tmc22;
            tmc22.tilemap    = &map22;
            tmc22.gameObject = &map22;
            world22.Register(&tmc22);

            Vec2 pos{ 3.5f, 1.25f + HH + 0.01f };
            Vec2 vel{ 0, 0 };
            bool grounded = false;
            int groundedFrames = 0;
            float drift = 0.0f;
            const float startX = pos.x;
            for (int i = 0; i < 120; ++i) {
                if (!grounded) vel.y -= 25.0f * dt;
                else           vel.y = 0.0f;
                auto hit = world22.SweepCapsule(pos, R, HH, { 0.0f, vel.y * dt },
                                                nullptr, false,
                                                grounded ? 0.4f : 0.0f, maxAngle30);
                pos = hit.position;
                if (hit.grounded) vel.y = 0;
                grounded = hit.grounded;
                if (i > 40 && grounded) groundedFrames++;
                drift = std::fabs(pos.x - startX);
            }
            CHECK(groundedFrames > 70, "22.5-slope is floor under 30-degree limit");
            CHECK(drift < 0.01f, "no slide on 22.5 under 30-degree limit");
        }
    }

    std::printf("=== Slope S24: wedged in too-steep V-valley - supported = grounded ===\n");
    {
        // V-яма из двух 45-склонов с лимитом 30°: оба контакта круче лимита,
        // но тело ОПЁРТО (спуск полностью заблокирован). Без wedged-support
        // правила grounded не ставился никогда: неубегаемая яма (прыжок
        // невозможен) + velocity расходилась до tunneling'а сквозь тайлы.
        //   y=1: . L R .    L=(1,1) upLeft, R=(2,1) upRight (V-долина)
        //   y=0: B B B B
        Tilemap mapV(ts);
        mapV.LoadFromGrid({
            {0,3,2,0},
            {1,1,1,1},
        });
        PhysicsWorld worldV;
        TilemapCollider tmcV;
        tmcV.tilemap    = &mapV;
        tmcV.gameObject = &mapV;
        worldV.Register(&tmcV);

        const float maxAngle30 = 30.0f * 3.14159265f / 180.0f;
        Vec2 pos{ 2.0f, 2.4f };
        Vec2 vel{ 0, 0 };
        bool grounded = false;
        int groundedFrames = 0;
        float minVy = 0.0f;
        for (int i = 0; i < 240; ++i) {
            if (!grounded) vel.y -= 25.0f * dt;
            else           vel.y = 0.0f;
            auto hit = worldV.SweepCapsule(pos, R, HH, { 0.0f, vel.y * dt },
                                           nullptr, false, 0.0f, maxAngle30);
            pos = hit.position;
            if (hit.grounded) vel.y = 0;
            grounded = hit.grounded;
            if (i > 60 && grounded) groundedFrames++;
            minVy = std::min(minVy, vel.y);
        }
        CHECK(groundedFrames > 150, "wedged body reports grounded (escapable pit)");
        CHECK(minVy > -5.0f, "velocity does not diverge while wedged");
        CHECK(pos.y > 1.5f, "body did not tunnel through the valley");
    }
}
