// One-way (jump-through) платформы: приземление сверху, проход снизу,
// стояние/ходьба, прозрачность для рейкастов, drop-through (ignoreOneWay
// в sweep + KinematicBody2D::DropThroughOneWay таймер + ручной флаг).

#include "TestUtil.h"

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {

// id 1 = solid box (ground/стены), id 2 = one-way платформа (solid сверху).
std::shared_ptr<Tileset> MakeOneWayTileset() {
    auto ts = std::make_shared<Tileset>();
    ts->tileSize = 1.0f;
    TileDef box;  box.solid = true;  ts->Define(1, box);
    TileDef ow;   ow.solid  = true;  ow.shape = TileShape::Box;  ow.oneWay = true;
    ts->Define(2, ow);
    return ts;
}

bool Near(float a, float b, float tol = 0.06f) { return std::fabs(a - b) < tol; }

} // namespace

void RunOneWayTests() {
    auto ts = MakeOneWayTileset();
    const float R  = 0.3f;
    const float HH = 0.85f;          // effHH = 0.85, высота капсулы 1.7
    const float dt = 1.0f / 60.0f;

    // Платформа one-way по миру x[1,3], top y=4; пол top y=1.
    //   row0 → y=3: . O O .   (O = one-way (1,3),(2,3))
    //   row3 → y=0: B B B B   (пол)
    Tilemap map(ts);
    map.LoadFromGrid({
        {0,2,2,0},
        {0,0,0,0},
        {0,0,0,0},
        {1,1,1,1},
    });
    PhysicsWorld world;
    TilemapCollider tmc;
    tmc.tilemap    = &map;
    tmc.gameObject = &map;
    world.Register(&tmc);

    std::printf("=== OneWay W1: land on platform top from above ===\n");
    {
        Vec2 pos{ 2.0f, 6.0f };       // выше платформы, x в пределах [1,3]
        Vec2 vel{ 0, 0 };
        bool grounded = false;
        for (int i = 0; i < 180; ++i) {
            if (!grounded) vel.y -= 25.0f * dt;
            else           vel.y = 0.0f;
            auto hit = world.SweepCapsule(pos, R, HH, { 0.0f, vel.y * dt },
                                          nullptr, false, grounded ? 0.4f : 0.0f);
            pos = hit.position;
            if (hit.grounded) vel.y = 0;
            grounded = hit.grounded;
        }
        CHECK(grounded, "landed grounded on the one-way platform");
        CHECK(Near(pos.y, 4.0f + HH), "rest height = platform top + HH");
    }

    std::printf("=== OneWay W2: jump up THROUGH from below ===\n");
    {
        // Тело целиком ниже платформы (top body = 2.5+0.85=3.35 < 4),
        // быстрый рывок вверх - проходит насквозь, не стопится.
        Vec2 pos{ 2.0f, 2.5f };
        auto hit = world.SweepCapsule(pos, R, HH, { 0.0f, 3.0f });
        CHECK(hit.position.y > 5.0f, "passed up through one-way (not blocked)");
        CHECK(!hit.ceiling, "no ceiling flag from one-way below");
    }

    std::printf("=== OneWay W3: stand and walk across without falling ===\n");
    {
        Vec2 pos{ 1.5f, 4.0f + HH + 0.01f };
        Vec2 vel{ 0, 0 };
        bool grounded = false;
        int ungrounded = 0;
        for (int i = 0; i < 90; ++i) {
            vel.x = 1.0f;                       // идём вправо по платформе
            if (!grounded) vel.y -= 25.0f * dt;
            else           vel.y = 0.0f;
            auto hit = world.SweepCapsule(pos, R, HH, vel * dt,
                                          nullptr, false, grounded ? 0.4f : 0.0f);
            pos = hit.position;
            if (hit.hitWall) vel.x = 0;
            if (hit.grounded || hit.ceiling) vel.y = 0;
            grounded = hit.grounded;
            // Считаем потерю опоры только пока тело ещё над платформой (x<2.7).
            if (i > 5 && !grounded && pos.x < 2.7f) ungrounded++;
        }
        CHECK(ungrounded == 0, "stayed grounded while walking the platform");
    }

    std::printf("=== OneWay W4: raycasts pass through one-way ===\n");
    {
        // Луч вверх сквозь платформу - ничего solid выше → промах.
        auto up = world.Raycast({ 2.0f, 2.0f }, { 0.0f, 1.0f }, 50.0f);
        CHECK(!up.collider, "upward ray passes through one-way (miss)");
        // Луч вниз СКВОЗЬ платформу (старт внутри её box-объёма y=3.5) →
        // one-way прозрачен → долетает до пола y=1.
        auto down = world.Raycast({ 2.0f, 3.5f }, { 0.0f, -1.0f }, 50.0f);
        CHECK(down.collider == &tmc && Near(down.point.y, 1.0f, 0.02f),
              "downward ray ignores one-way, hits the ground");
    }

    std::printf("=== OneWay W5: SweepCapsule ignoreOneWay drops through ===\n");
    {
        const Vec2 rest{ 2.0f, 4.0f + HH };
        auto held = world.SweepCapsule(rest, R, HH, { 0.0f, -0.05f },
                                       nullptr, false, 0.0f, 0.78539816f,
                                       /*ignoreOneWay=*/false);
        CHECK(held.grounded && Near(held.position.y, 4.0f + HH),
              "ignoreOneWay=false: held on platform");
        auto dropped = world.SweepCapsule(rest, R, HH, { 0.0f, -0.05f },
                                          nullptr, false, 0.0f, 0.78539816f,
                                          /*ignoreOneWay=*/true);
        CHECK(!dropped.grounded && dropped.position.y < 4.0f + HH - 0.01f,
              "ignoreOneWay=true: dropped through (no contact)");
    }

    // --- KinematicBody2D-уровень: DropThroughOneWay таймер + ручной флаг --
    auto makeBody = [&](GameObject& go, Vec2 start) -> KinematicBody2D* {
        go.transform.SetPosition(start);
        auto* col = go.AddComponent<CapsuleCollider>(R, HH);
        col->isTrigger = false;
        world.Register(col);
        auto* body = go.AddComponent<KinematicBody2D>();
        body->shape = col;                 // явно, без OnStart auto-resolve
        body->lastMove.position = start;
        return body;
    };

    PhysicsWorld* prevCurrent = Physics::Current();
    Physics::SetCurrent(&world);

    std::printf("=== OneWay W6: DropThroughOneWay() timer drops to ground ===\n");
    {
        GameObject go;
        auto* body = makeBody(go, { 2.0f, 4.0f + HH });
        bool dropped = false;
        for (int i = 0; i < 200; ++i) {
            if (!body->IsOnFloor()) body->velocity.y -= 25.0f * dt;
            else                    body->velocity.y = 0.0f;
            if (i == 10) { body->DropThroughOneWay(); dropped = true; }
            body->OnFixedUpdate(dt);
        }
        CHECK(dropped, "drop requested");
        CHECK(Near(go.transform.position().y, 1.0f + HH),
              "fell through platform and landed on the ground");
        world.Unregister(go.GetComponent<CapsuleCollider>());
    }

    std::printf("=== OneWay W7: manual ignoreOneWay flag ===\n");
    {
        // Флаг true с первого кадра - проваливается на пол.
        GameObject go;
        auto* body = makeBody(go, { 2.0f, 4.0f + HH });
        body->ignoreOneWay = true;
        for (int i = 0; i < 200; ++i) {
            if (!body->IsOnFloor()) body->velocity.y -= 25.0f * dt;
            else                    body->velocity.y = 0.0f;
            body->OnFixedUpdate(dt);
        }
        CHECK(Near(go.transform.position().y, 1.0f + HH),
              "ignoreOneWay=true: dropped to the ground");
        world.Unregister(go.GetComponent<CapsuleCollider>());

        // Флаг false (default) - стоит на платформе.
        GameObject go2;
        auto* body2 = makeBody(go2, { 2.0f, 4.0f + HH });
        for (int i = 0; i < 120; ++i) {
            if (!body2->IsOnFloor()) body2->velocity.y -= 25.0f * dt;
            else                     body2->velocity.y = 0.0f;
            body2->OnFixedUpdate(dt);
        }
        CHECK(body2->IsOnFloor() && Near(go2.transform.position().y, 4.0f + HH),
              "ignoreOneWay=false: stays on the platform");
        world.Unregister(go2.GetComponent<CapsuleCollider>());
    }

    Physics::SetCurrent(prevCurrent);

    std::printf("=== OneWay W8: flag change cancels pending drop timer ===\n");
    {
        // Стек из двух one-way платформ (A top 5, B top 3) + пол top 1.
        //   row0 → y=4: A (1,4),(2,4)  top 5
        //   row2 → y=2: B (1,2),(2,2)  top 3
        //   row4 → y=0: пол            top 1
        Tilemap mapS(ts);
        mapS.LoadFromGrid({
            {0,2,2,0},
            {0,0,0,0},
            {0,2,2,0},
            {0,0,0,0},
            {1,1,1,1},
        });
        PhysicsWorld worldS;
        TilemapCollider tmcS;
        tmcS.tilemap    = &mapS;
        tmcS.gameObject = &mapS;
        worldS.Register(&tmcS);
        PhysicsWorld* prev = Physics::Current();
        Physics::SetCurrent(&worldS);

        auto run = [&](bool cancelTimer) {
            GameObject go;
            go.transform.SetPosition({ 2.0f, 5.0f + HH });
            auto* col = go.AddComponent<CapsuleCollider>(R, HH);
            col->isTrigger = false;
            worldS.Register(col);
            auto* body = go.AddComponent<KinematicBody2D>();
            body->shape = col;
            body->lastMove.position = { 2.0f, 5.0f + HH };
            body->ignoreOneWay = true;        // проваливаемся сквозь A
            bool didTrigger = false;
            for (int i = 0; i < 220; ++i) {
                if (!body->IsOnFloor()) body->velocity.y -= 25.0f * dt;
                else                    body->velocity.y = 0.0f;
                const float y = go.transform.position().y;
                // Ниже A, выше B: даём стрей-таймер + (опц.) гасим его
                // ручным изменением флага true→false.
                if (!didTrigger && y < 5.0f && y > 3.0f + HH) {
                    body->DropThroughOneWay();          // стрей-таймер
                    if (cancelTimer) body->ignoreOneWay = false; // отмена
                    didTrigger = true;
                }
                body->OnFixedUpdate(dt);
            }
            const float fy = go.transform.position().y;
            worldS.Unregister(col);
            return fy;
        };

        const float cancelled = run(true);   // флаг-false гасит таймер → на B
        const float kept      = run(false);  // таймер жив → сквозь B на пол
        CHECK(Near(cancelled, 3.0f + HH, 0.12f),
              "flag-false write cancelled stray timer → landed on B");
        CHECK(kept < 3.0f + HH - 0.3f,
              "uncancelled timer skipped B (control)");

        Physics::SetCurrent(prev);
    }

    std::printf("=== OneWay W9: fast fall does NOT teleport up from below ===\n");
    {
        // Регрессия: быстрое падение (delta проскакивает ниже дна
        // платформы за один capped sub-step) раньше телепортировало тело
        // ВВЕРХ на платформу (unbounded pen). Теперь band-clamp: тонкая
        // платформа не ловит то, что уже под ней → проходит на пол.
        Vec2 pos{ 2.0f, 4.0f + HH };          // на верху платформы (top 4)
        auto hit = world.SweepCapsule(pos, R, HH, { 0.0f, -15.0f });
        CHECK(hit.position.y < 3.0f, "fast fall not caught/teleported by one-way");
        // Повторный resolve до покоя - должен осесть на ПОЛУ (top 1), не на платформе.
        Vec2 p2 = hit.position;
        Vec2 vel{ 0, 0 };
        bool grounded = false;
        for (int i = 0; i < 120; ++i) {
            if (!grounded) vel.y -= 25.0f * dt; else vel.y = 0.0f;
            auto h = world.SweepCapsule(p2, R, HH, { 0.0f, vel.y * dt },
                                        nullptr, false, grounded ? 0.4f : 0.0f);
            p2 = h.position; if (h.grounded) vel.y = 0; grounded = h.grounded;
        }
        CHECK(Near(p2.y, 1.0f + HH), "fast-fall body settled on the ground");
    }

    std::printf("=== OneWay W10: drop-through works under weak gravity ===\n");
    {
        // Регрессия: wall-clock таймер 0.12s под слабой гравитацией не
        // успевал увести тело ниже slop → re-catch → застревание. Release
        // по СМЕЩЕНИЮ - gravity-independent.
        PhysicsWorld* prev = Physics::Current();
        Physics::SetCurrent(&world);
        GameObject go;
        auto* body = makeBody(go, { 2.0f, 4.0f + HH });
        const float gWeak = 5.0f;
        for (int i = 0; i < 400; ++i) {
            if (!body->IsOnFloor()) body->velocity.y -= gWeak * dt;
            else                    body->velocity.y = 0.0f;
            if (i == 10) body->DropThroughOneWay();
            body->OnFixedUpdate(dt);
        }
        CHECK(Near(go.transform.position().y, 1.0f + HH, 0.1f),
              "weak-gravity drop-through reached the ground (no stick)");
        world.Unregister(go.GetComponent<CapsuleCollider>());
        Physics::SetCurrent(prev);
    }

    std::printf("=== OneWay W11: one-way beside a solid wall - no launch ===\n");
    {
        // Регрессия F6: solid-стена рядом с one-way теряла боковую грань
        // (фильтр швов считал one-way solid-соседом) → тело сбоку
        // выкидывало ВВЕРХ на платформу. one-way должен быть прозрачен
        // для фильтров.
        //   row0 → y=1: O W .   O=one-way (0,1) top2, W=solid (1,1) spans[1,2]
        //   row1 → y=0: B B B   пол
        Tilemap mapW(ts);
        mapW.LoadFromGrid({
            {2,1,0},
            {1,1,1},
        });
        PhysicsWorld worldW;
        TilemapCollider tmcW;
        tmcW.tilemap    = &mapW;
        tmcW.gameObject = &mapW;
        worldW.Register(&tmcW);

        // Тело на полу (top1) слева от стены (стена x[1,2]), идёт вправо.
        // Низ тела = 1.0 (ниже верха one-way top2) → подходит сбоку.
        Vec2 pos{ 0.5f, 1.0f + HH };
        Vec2 vel{ 0, 0 };
        bool grounded = false;
        bool sawWall = false;
        float maxY = pos.y;
        for (int i = 0; i < 120; ++i) {
            vel.x = 3.0f;
            if (!grounded) vel.y -= 25.0f * dt; else vel.y = 0.0f;
            auto hit = worldW.SweepCapsule(pos, R, HH, vel * dt,
                                           nullptr, false, grounded ? 0.4f : 0.0f);
            pos = hit.position;
            if (hit.hitWall) { sawWall = true; vel.x = 0; }
            if (hit.grounded || hit.ceiling) vel.y = 0;
            grounded = hit.grounded;
            maxY = std::max(maxY, pos.y);
        }
        CHECK(sawWall, "stopped by the solid wall beside the one-way");
        CHECK(maxY < 1.0f + HH + 0.1f, "no upward launch onto the platform");
        CHECK(pos.x < 1.0f - R + 0.06f, "stayed left of the wall");
    }
}
