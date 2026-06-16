// Rigidbody2D vs Tilemap: динамические тела против tile grid'а через
// composite narrowphase (Step Phase 3). Мячи покоятся/прыгают/катятся по
// склонам, боксы лежат и скользят через швы, события OnCollision* фаерятся.
//
// Допуски щедрые: solver итеративный, проверяем качественное поведение.

#include "TestUtil.h"

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {

constexpr float kDt = 1.0f / 50.0f;

std::shared_ptr<Tileset> MakeRbTileset() {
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
    return ts;
}

struct DynBody {
    GameObject go;
    Collider*    col = nullptr;
    Rigidbody2D* rb  = nullptr;

    template<typename TCol, typename... Args>
    void Make(PhysicsWorld& world, Vec2 pos, Args&&... args) {
        go.transform.SetPosition(pos);
        col = go.AddComponent<TCol>(std::forward<Args>(args)...);
        col->isTrigger = false;
        rb = go.AddComponent<Rigidbody2D>();
        world.Register(col);
    }
};

// GameObject с подсчётом collision-событий.
struct EventBody : GameObject {
    int enters = 0;
    int exits  = 0;
    void OnCollisionEnter(Collider*, const Contact&) override { ++enters; }
    void OnCollisionExit (Collider*) override { ++exits; }
};

struct TileWorld {
    Tilemap         map;
    PhysicsWorld    world;
    TilemapCollider tmc;

    TileWorld(std::shared_ptr<Tileset> ts,
              const std::vector<std::vector<int>>& grid)
        : map(std::move(ts))
    {
        map.LoadFromGrid(grid);
        tmc.tilemap    = &map;
        tmc.gameObject = &map;
        world.Register(&tmc);
    }
};

} // namespace

void RunRigidbodyTilemapTests() {
    auto ts = MakeRbTileset();

    std::printf("=== RB-Tilemap T1: ball rests on tile floor ===\n");
    {
        TileWorld tw(ts, { {1,1,1,1,1,1} });   // пол, top y=1
        DynBody ball;
        ball.Make<CircleCollider>(tw.world, { 3.0f, 3.0f }, 0.5f);
        ball.rb->restitution = 0.0f;
        for (int i = 0; i < 200; ++i) tw.world.Step(kDt);
        CHECK(std::fabs(ball.rb->velocity.y) < 0.5f, "ball settled on tiles");
        CHECK(std::fabs(ball.go.transform.position().y - 1.5f) < 0.1f,
              "ball rests at floor + radius");
    }

    std::printf("=== RB-Tilemap T2: ball bounces off tiles (e=0.8) ===\n");
    {
        TileWorld tw(ts, { {1,1,1,1,1,1} });
        DynBody ball;
        ball.Make<CircleCollider>(tw.world, { 3.0f, 4.0f }, 0.5f);
        ball.rb->restitution = 0.8f;
        bool bounced = false;
        float apex = 0.0f;
        float prevVy = 0.0f;
        for (int i = 0; i < 300; ++i) {
            tw.world.Step(kDt);
            const float vy = ball.rb->velocity.y;
            if (!bounced && prevVy < -1.0f && vy > 1.0f) bounced = true;
            if (bounced) apex = std::max(apex, ball.go.transform.position().y);
            prevVy = vy;
        }
        CHECK(bounced, "ball bounced off the tile floor");
        // Drop 2.5 с e=0.8 - апекс отскока порядка 0.5-2.0 над полом.
        CHECK(apex > 1.5f + 0.3f && apex < 4.0f, "bounce apex in plausible range");
    }

    std::printf("=== RB-Tilemap T3: ball rolls down a 45 tile slope ===\n");
    {
        //   y=1: W . . S . .     S=(3,1) upRight, W=(0,1) стенка-упор
        //   y=0: B B B B B B     скат влево-вниз на пол
        TileWorld tw(ts, {
            {1,0,0,2,0,0},
            {1,1,1,1,1,1},
        });
        DynBody ball;
        ball.Make<CircleCollider>(tw.world, { 3.6f, 2.6f }, 0.3f);
        ball.rb->restitution = 0.0f;
        ball.col->friction = 0.0f;     // чистое скатывание без сцепления
        float minVx = 0.0f;
        for (int i = 0; i < 200; ++i) {
            tw.world.Step(kDt);
            minVx = std::min(minVx, ball.rb->velocity.x);
        }
        CHECK(minVx < -0.8f, "ball accelerated downhill (vx < -0.8)");
        CHECK(ball.go.transform.position().x < 3.0f, "ball left the slope leftwards");
        CHECK(std::fabs(ball.go.transform.position().y - 1.3f) < 0.15f,
              "ball ended on the floor (held by the wall)");
    }

    std::printf("=== RB-Tilemap T4: box rests flat on tile floor ===\n");
    {
        TileWorld tw(ts, { {1,1,1,1,1,1} });
        DynBody box;
        box.Make<BoxCollider>(tw.world, { 3.0f, 2.5f }, Vec2{ 0.8f, 0.8f });
        box.rb->restitution = 0.0f;
        for (int i = 0; i < 250; ++i) tw.world.Step(kDt);
        const float rot = box.go.transform.Rotation2D();
        CHECK(std::fabs(box.rb->velocity.y) < 0.5f, "box settled on tiles");
        CHECK(std::fabs(box.go.transform.position().y - 1.4f) < 0.1f,
              "box rests at floor + halfsize");
        CHECK(std::fabs(rot) < 0.1f, "box did not rotate at rest");
    }

    std::printf("=== RB-Tilemap T5: box slides across tile seams ===\n");
    {
        // Длинный пол: бокс с горизонтальной скоростью скользит через швы
        // без подпрыгивания и фантомных wall-стопов (internal-edge filter
        // в CollectConvexContacts).
        TileWorld tw(ts, { {1,1,1,1,1,1,1,1,1,1,1,1} });
        DynBody box;
        box.Make<BoxCollider>(tw.world, { 1.5f, 1.45f }, Vec2{ 0.8f, 0.8f });
        box.rb->restitution = 0.0f;
        box.col->friction = 0.0f;      // лёд: швы - единственное препятствие
        box.rb->velocity = { 4.0f, 0.0f };
        float maxY = 0.0f, minVx = 10.0f;
        for (int i = 0; i < 100; ++i) {
            tw.world.Step(kDt);
            maxY = std::max(maxY, box.go.transform.position().y);
            minVx = std::min(minVx, box.rb->velocity.x);
        }
        CHECK(box.go.transform.position().x > 7.0f, "box slid across many tiles");
        CHECK(maxY < 1.4f + 0.1f, "no hopping at tile seams");
        CHECK(minVx > 3.0f, "no phantom wall-stops at seams");
    }

    std::printf("=== RB-Tilemap T6: ball bounces off a tile wall ===\n");
    {
        //   y=1..2: стена x=6
        //   y=0: пол
        TileWorld tw(ts, {
            {0,0,0,0,0,0,1},
            {0,0,0,0,0,0,1},
            {1,1,1,1,1,1,1},
        });
        DynBody ball;
        ball.Make<CircleCollider>(tw.world, { 2.0f, 1.6f }, 0.5f);
        ball.rb->restitution = 0.8f;
        ball.col->friction = 0.0f;
        ball.rb->useGravity = false;   // чистый горизонтальный пинг
        ball.rb->velocity = { 5.0f, 0.0f };
        bool reversed = false;
        for (int i = 0; i < 120; ++i) {
            tw.world.Step(kDt);
            if (ball.rb->velocity.x < -2.0f) { reversed = true; break; }
        }
        CHECK(reversed, "ball bounced back from the tile wall");
        CHECK(ball.go.transform.position().x < 5.6f, "ball did not enter the wall");
    }

    std::printf("=== RB-Tilemap T7: OnCollisionEnter fires vs tilemap ===\n");
    {
        TileWorld tw(ts, { {1,1,1,1} });
        EventBody body;
        body.transform.SetPosition({ 2.0f, 3.0f });
        auto* col = body.AddComponent<CircleCollider>(0.5f);
        col->isTrigger = false;
        auto* rb = body.AddComponent<Rigidbody2D>();
        rb->restitution = 0.0f;
        tw.world.Register(col);
        for (int i = 0; i < 120; ++i) tw.world.Step(kDt);
        CHECK(body.enters >= 1, "OnCollisionEnter fired for tilemap contact");
        CHECK(std::fabs(body.transform.position().y - 1.5f) < 0.1f,
              "event body rests on tiles");
    }

    std::printf("=== RB-Tilemap T8: slow box passes the slope-foot weld ===\n");
    {
        // Сварка подножия: пол + 45-склон. SAT соседнего slope-тайла на
        // сварке выбирал X-ось (фантомная стенка) - бокс медленнее ~1 м/с
        // замирал на месте. Диагональный фильтр в CollectConvexContacts
        // обязан съесть фантом.
        //   y=1: . . . . S .    S=(4,1) upRight
        //   y=0: B B B B B B
        TileWorld tw(ts, {
            {0,0,0,0,2,0},
            {1,1,1,1,1,1},
        });
        DynBody box;
        box.Make<BoxCollider>(tw.world, { 2.0f, 1.41f }, Vec2{ 0.8f, 0.8f });
        box.rb->restitution = 0.0f;
        box.col->friction = 0.0f;
        box.rb->velocity = { 0.8f, 0.0f };   // медленнее порога фантома
        float maxX = 0.0f;
        for (int i = 0; i < 150; ++i) {
            tw.world.Step(kDt);
            maxX = std::max(maxX, box.go.transform.position().x);
        }
        // Подножие склона на x=4. Фантом freeze'ил бокс ЗА ~0.02 ДО сварки
        // с vx ровно 0. Честная физика: бокс доезжает до сварки, носом
        // заезжает на склон (правый край > 4.0) и откатывается (энергии
        // 0.8 м/с на 45° не хватает - это корректный recoil, не фантом).
        CHECK(maxX + 0.4f > 4.0f, "slow box reached the foot weld and nosed up");
        CHECK(std::fabs(box.rb->velocity.x) > 0.05f,
              "box recoiled, not frozen dead at the weld");
    }

    std::printf("=== RB-Tilemap T9: fast-falling box does not tunnel ===\n");
    {
        // Падение 45 м/с: центроид проскакивает центр тайла за шаг -
        // перевёрнутая центроид-нормаль PolyPoly либо выталкивала бокс
        // СКВОЗЬ пол, либо фильтр шва съедал контакт. Deep-embed escape
        // обязан вытолкнуть наверх.
        TileWorld tw(ts, {
            {1,1,1,1},
            {1,1,1,1},   // пол толщиной 2 (фильтр-ветка находки)
        });
        DynBody box;
        box.Make<BoxCollider>(tw.world, { 2.0f, 2.6f }, Vec2{ 0.5f, 0.5f });
        box.rb->restitution = 0.0f;
        box.rb->velocity = { 0.0f, -45.0f };
        float minY = 100.0f;
        for (int i = 0; i < 150; ++i) {
            tw.world.Step(kDt);
            minY = std::min(minY, box.go.transform.position().y);
        }
        CHECK(box.go.transform.position().y > 1.5f, "box ended above the floor");
        CHECK(minY > -1.0f, "box never fell through the world");
    }

    std::printf("=== RB-Tilemap T10: CCD bullet stops at a tile wall ===\n");
    {
        //   стена x=5..6 (колонна на всю высоту карты)
        TileWorld tw(ts, {
            {0,0,0,0,0,1},
            {0,0,0,0,0,1},
            {0,0,0,0,0,1},
        });
        DynBody bullet;
        bullet.Make<BoxCollider>(tw.world, { 1.0f, 1.5f }, Vec2{ 0.2f, 0.2f });
        bullet.rb->useGravity  = false;
        bullet.rb->useCCD      = true;
        bullet.rb->restitution = 0.0f;
        bullet.rb->velocity = { 150.0f, 0.0f };   // 3 единицы/кадр
        for (int i = 0; i < 50; ++i) tw.world.Step(kDt);
        CHECK(bullet.go.transform.position().x < 5.1f,
              "CCD bullet stopped at the tile wall (no tunneling)");
    }

    std::printf("=== RB-Tilemap T11: no CollisionExit without Enter ===\n");
    {
        // Kinematic RB, перекрывающий тайл: silent-пара (resolve нет) не
        // должна трекаться - её исчезновение стреляло OnCollisionExit без
        // парного Enter (ref-counting game-кода уходил в минус).
        TileWorld tw(ts, { {1,1,1,1} });
        EventBody body;
        body.transform.SetPosition({ 2.0f, 1.9f });   // перекрытие 0.1
        auto* col = body.AddComponent<BoxCollider>(Vec2{ 1.0f, 1.0f });
        col->isTrigger = false;
        auto* rb = body.AddComponent<Rigidbody2D>();
        rb->isKinematic = true;
        tw.world.Register(col);
        for (int i = 0; i < 30; ++i) tw.world.Step(kDt);
        body.transform.SetPosition({ 2.0f, 5.0f });   // телепорт прочь
        for (int i = 0; i < 30; ++i) tw.world.Step(kDt);
        CHECK(body.exits <= body.enters, "no CollisionExit without matching Enter");
    }
}
