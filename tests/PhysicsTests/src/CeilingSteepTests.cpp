// Ceiling-склоны (solid выше кромки: своды пещер) + steep 2:1 пары (63.4°,
// вертикальный стек Low/High). Capsule/AABB/Raycast/слайд против лимита угла.

#include "TestUtil.h"

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {

std::shared_ptr<Tileset> MakeCsTileset() {
    auto ts = std::make_shared<Tileset>();
    ts->tileSize = 1.0f;
    auto def = [&](TileId id, TileShape shape) {
        TileDef d;
        d.uvRect = { 0, 0, 1, 1 };
        d.solid  = true;
        d.shape  = shape;
        ts->Define(id, d);
    };
    def(1,  TileShape::Box);
    def(2,  TileShape::SlopeUpRight);
    def(6,  TileShape::SlopeUpRightSteepLow);
    def(7,  TileShape::SlopeUpRightSteepHigh);
    def(8,  TileShape::CeilingDownRight);
    def(9,  TileShape::CeilingDownLeft);
    def(10, TileShape::CeilingDownRightLow);
    def(11, TileShape::CeilingDownRightHigh);
    return ts;
}

bool Near(float a, float b, float tol = 0.05f) { return std::fabs(a - b) < tol; }

} // namespace

void RunCeilingSteepTests() {
    auto ts = MakeCsTileset();
    const float R  = 0.3f;
    const float HH = 0.85f;
    const float dt = 1.0f / 60.0f;

    // Пещера: пол y=0 (top 1), наклонный свод CeilingDownRight на y=3
    // (кромка (2,4)->(3,3)) + продолжение CeilingDownRight (3,3)->(4,2)?
    // Для простоты один тайл свода + box-крыша вокруг.
    //   y=3: B C . .      C=(1,3) ceilingDownRight: кромка (1,4)->(2,3)
    //   y=0: B B B B
    Tilemap mapC(ts);
    mapC.LoadFromGrid({
        {1,8,0,0},
        {0,0,0,0},
        {0,0,0,0},
        {1,1,1,1},
    });
    PhysicsWorld worldC;
    TilemapCollider tmcC;
    tmcC.tilemap    = &mapC;
    tmcC.gameObject = &mapC;
    worldC.Register(&tmcC);

    std::printf("=== CeilSteep C1: jump into sloped ceiling - bonk + clamp ===\n");
    {
        // Прыжок строго вверх под сводом x=1.5: кромка y(1.5) = 4-0.5 = 3.5.
        // Голова (центр + HH) обязана остаться ниже кромки.
        Vec2 pos{ 1.5f, 1.0f + HH };
        Vec2 vel{ 0.0f, 12.0f };
        bool sawCeiling = false;
        float maxHead = 0.0f;
        for (int i = 0; i < 150; ++i) {
            Vec2 delta{ 0.0f, vel.y * dt - 0.5f * 25.0f * dt * dt };
            vel.y -= 25.0f * dt;
            auto hit = worldC.SweepCapsule(pos, R, HH, delta);
            pos = hit.position;
            if (hit.ceiling) { sawCeiling = true; vel.y = std::min(vel.y, 0.0f); }
            if (hit.grounded) vel.y = std::max(vel.y, 0.0f);
            maxHead = std::max(maxHead, pos.y + HH);
        }
        CHECK(sawCeiling, "sloped ceiling reported ceiling flag");
        CHECK(maxHead < 3.5f + 0.05f, "head did not pass the ceiling line");
        CHECK(std::fabs(pos.y - (1.0f + HH)) < 0.1f, "returned to the floor");
    }

    std::printf("=== CeilSteep C2: standing on TOP of a ceiling tile ===\n");
    {
        // Верх ceiling-тайла - полноценный пол (full-width). (1,3): top y=4.
        Vec2 pos{ 1.5f, 4.0f + HH + 0.3f };
        Vec2 vel{ 0, 0 };
        bool grounded = false;
        int groundedFrames = 0;
        for (int i = 0; i < 120; ++i) {
            if (!grounded) vel.y -= 25.0f * dt;
            else           vel.y = 0.0f;
            auto hit = worldC.SweepCapsule(pos, R, HH, { 0.0f, vel.y * dt },
                                           nullptr, false, grounded ? 0.4f : 0.0f);
            pos = hit.position;
            if (hit.grounded) vel.y = 0;
            grounded = hit.grounded;
            if (i > 40 && grounded) groundedFrames++;
        }
        CHECK(groundedFrames > 60, "stands on top of the ceiling tile");
        CHECK(Near(pos.y, 4.0f + HH, 0.1f), "rest height = tile top + HH");
    }

    std::printf("=== CeilSteep C3: AABB pushed down by sloped ceiling ===\n");
    {
        Vec2 pos{ 1.5f, 2.0f };
        Vec2 vel{ 0.0f, 10.0f };
        bool sawCeiling = false;
        float maxTop = 0.0f;
        for (int i = 0; i < 120; ++i) {
            Vec2 delta{ 0.0f, vel.y * dt };
            vel.y -= 25.0f * dt;
            auto hit = worldC.SweepAABB(pos, { 0.4f, 0.4f }, delta);
            pos = hit.position;
            if (hit.ceiling) { sawCeiling = true; vel.y = std::min(vel.y, 0.0f); }
            if (hit.grounded) vel.y = std::max(vel.y, 0.0f);
            maxTop = std::max(maxTop, pos.y + 0.4f);
        }
        // Деепест верхний угол AABB (правый, x=1.9): кромка y(1.9)=3.1.
        CHECK(sawCeiling, "AABB: ceiling flag from sloped ceiling");
        CHECK(maxTop < 3.1f + 0.05f, "AABB top stayed below the line at its corner");
    }

    std::printf("=== CeilSteep C4: raycast hits ceiling underside ===\n");
    {
        auto hit = worldC.Raycast({ 1.5f, 2.0f }, { 0.0f, 1.0f }, 50.0f);
        CHECK(hit.collider == &tmcC && Near(hit.point.y, 3.5f, 0.02f),
              "upward ray hits the sloped underside");
        // Outward-нормаль кромки - вниз-вправо (для DownRight: down-right).
        CHECK(hit.normal.y < -0.5f, "underside normal points downward");
        auto inside = worldC.Raycast({ 1.2f, 3.9f }, { 0.0f, 1.0f }, 50.0f);
        CHECK(inside.collider == &tmcC && inside.distance == 0.0f,
              "ray from inside ceiling solid blocked at t=0");
    }

    std::printf("=== CeilSteep C5: 22.5 ceiling pair continuity ===\n");
    {
        //   y=2: H L .     H=(0,2) DownRightHigh (1->0.5), L=(1,2) DownRightLow
        //   y=0: B B B     (0.5->0): кромка непрерывна (0,3)->(2,2)... в world:
        Tilemap mapP(ts);
        mapP.LoadFromGrid({
            {11,10,0},
            {0,0,0},
            {1,1,1},
        });
        PhysicsWorld worldP;
        TilemapCollider tmcP;
        tmcP.tilemap    = &mapP;
        tmcP.gameObject = &mapP;
        worldP.Register(&tmcP);

        // Кромка: y = 3 - 0.5x (от (0,3) до (2,2)). Лучи вверх по трём x.
        for (float x : { 0.4f, 0.99f, 1.6f }) {
            auto hit = worldP.Raycast({ x, 1.2f }, { 0.0f, 1.0f }, 50.0f);
            char msg[64];
            std::snprintf(msg, sizeof(msg), "22.5 ceiling edge at x=%.2f", x);
            CHECK(hit.collider == &tmcP && Near(hit.point.y, 3.0f - 0.5f * x, 0.03f),
                  msg);
        }
        // Капсула прыгает под High-тайлом (x=0.5: кромка 2.75, зазор 1.75 -
        // капсула высотой 1.7 помещается; на x=1 зазор 1.5 - тело было бы
        // защемлено с нулевого кадра, это отдельная pinch-семантика).
        Vec2 pos{ 0.5f, 1.0f + HH };
        Vec2 vel{ 0.0f, 10.0f };
        float maxHead = 0.0f;
        for (int i = 0; i < 120; ++i) {
            Vec2 delta{ 0.0f, vel.y * dt };
            vel.y -= 25.0f * dt;
            auto hit = worldP.SweepCapsule(pos, R, HH, delta);
            pos = hit.position;
            if (hit.ceiling)  vel.y = std::min(vel.y, 0.0f);
            if (hit.grounded) vel.y = std::max(vel.y, 0.0f);
            maxHead = std::max(maxHead, pos.y + HH);
        }
        CHECK(maxHead < (3.0f - 0.25f) + 0.05f, "head below the pair edge at x=0.5");
    }

    // Steep-стек: поверхность (4,1)->(5,3) - подъём 2 за ширину тайла.
    // Плато СПРАВА от steepHigh (поверхность кончается в его top-left
    // углу), стенка под ним.
    //   y=2: . . . . H P    H=(4,2) steepHigh, P=(5,2) box (top y=3)
    //   y=1: . . . . L W    L=(4,1) steepLow,  W=(5,1) box
    //   y=0: B B B B B B
    Tilemap mapS(ts);
    mapS.LoadFromGrid({
        {0,0,0,0,0,0,1},
        {0,0,0,0,7,1,1},
        {0,0,0,0,6,1,1},
        {1,1,1,1,1,1,1},
    });
    PhysicsWorld worldS;
    TilemapCollider tmcS;
    tmcS.tilemap    = &mapS;
    tmcS.gameObject = &mapS;
    worldS.Register(&tmcS);

    std::printf("=== CeilSteep S1: steep too steep for default 45 limit ===\n");
    {
        // Идём вправо в steep-подножие (поверхность (4,1)->(4.5,3)): при
        // default maxFloorAngle тело НЕ забирается (соскальзывает), но и
        // не катапультируется на вершину.
        Vec2 pos{ 2.5f, 1.0f + HH };
        Vec2 vel{ 0, 0 };
        bool grounded = false;
        float maxY = 0.0f;
        for (int i = 0; i < 200; ++i) {
            vel.x = 3.0f;
            if (!grounded) vel.y -= 25.0f * dt;
            else           vel.y = 0.0f;
            auto hit = worldS.SweepCapsule(pos, R, HH, vel * dt, nullptr, false,
                                           grounded ? 0.4f : 0.0f);
            pos = hit.position;
            if (hit.hitWall) vel.x = 0;
            if (hit.grounded || hit.ceiling) vel.y = 0;
            grounded = hit.grounded;
            maxY = std::max(maxY, pos.y);
        }
        CHECK(maxY < 1.0f + HH + 1.0f, "body did not climb the steep slope");
        CHECK(pos.x < 4.6f, "body did not pass through the steep column");
    }

    std::printf("=== CeilSteep S2: climbable with maxFloorAngle = 70 deg ===\n");
    {
        const float maxAngle70 = 70.0f * 3.14159265f / 180.0f;
        Vec2 pos{ 3.0f, 1.0f + HH };
        Vec2 vel{ 0, 0 };
        bool grounded = false;
        float maxY = 0.0f;
        int groundedFrames = 0;
        for (int i = 0; i < 300; ++i) {
            vel.x = 2.0f;
            if (!grounded) vel.y -= 25.0f * dt;
            else           vel.y = 0.0f;
            auto hit = worldS.SweepCapsule(pos, R, HH, vel * dt, nullptr, false,
                                           grounded ? 0.5f : 0.0f, maxAngle70);
            pos = hit.position;
            if (hit.hitWall) vel.x = 0;
            if (hit.grounded || hit.ceiling) vel.y = 0;
            grounded = hit.grounded;
            maxY = std::max(maxY, pos.y);
            if (grounded) groundedFrames++;
        }
        // Поверхность стека: от (4,1) до (5,3) - подъём на 2; дальше плато
        // (5,2) top y=3 со стенкой в конце.
        CHECK(maxY > 1.0f + HH + 1.2f, "climbed well up the steep surface");
        CHECK(pos.x > 5.0f && Near(pos.y, 3.0f + HH, 0.15f),
              "topped out onto the plateau");
        CHECK(groundedFrames > 100, "grounded held while climbing (70-deg limit)");
    }

    std::printf("=== CeilSteep S3: standing on steep slides down (45 limit) ===\n");
    {
        // Ставим тело на steep-поверхность (x=4.25, surf y = 1 + 2*0.25 = 2).
        Vec2 pos{ 4.25f - 0.21f, 2.0f + HH };   // чуть левее, каплей на склон
        Vec2 vel{ 0, 0 };
        bool grounded = false;
        int groundedFrames = 0;
        for (int i = 0; i < 150; ++i) {
            if (!grounded) vel.y -= 25.0f * dt;
            else           vel.y = 0.0f;
            auto hit = worldS.SweepCapsule(pos, R, HH, { 0.0f, vel.y * dt },
                                           nullptr, false, 0.0f);
            pos = hit.position;
            if (hit.grounded) vel.y = 0;
            grounded = hit.grounded;
            if (grounded && pos.y > 1.0f + HH + 0.1f) groundedFrames++;
        }
        CHECK(groundedFrames <= 5, "steep is not floor under default limit");
        CHECK(std::fabs(pos.y - (1.0f + HH)) < 0.15f, "slid down to the floor");
    }

    std::printf("=== CeilSteep S4: raycast against steep surface ===\n");
    {
        // Горизонтальный луч в steep-стек на y=2.0: поверхность x(y=2) = 4.5.
        auto hit = worldS.Raycast({ 2.0f, 2.0f }, { 1.0f, 0.0f }, 50.0f);
        CHECK(hit.collider == &tmcS && Near(hit.point.x, 4.5f, 0.03f),
              "ray hits the steep surface mid-stack");
        // Нормаль steep: (-2,1)/sqrt5 = (-0.894, 0.447).
        CHECK(Near(hit.normal.x, -0.894f, 0.05f) && Near(hit.normal.y, 0.447f, 0.05f),
              "steep surface normal (-0.894, 0.447)");
    }

    std::printf("=== CeilSteep C6: jump near exposed ceiling tip - no teleport ===\n");
    {
        // Прыжок СПРАВА от пещеры (worldC): exposed-носик свода (1,4).
        // Раньше tip-контакт без X-гейта давал pen 1.5 - тело
        // телепортировалось сквозь колонну и вставало НА крышу.
        Vec2 pos{ 2.2f, 1.0f + HH };
        Vec2 vel{ 0.0f, 12.0f };
        float minX = pos.x;
        for (int i = 0; i < 150; ++i) {
            Vec2 delta{ 0.0f, vel.y * dt - 0.5f * 25.0f * dt * dt };
            vel.y -= 25.0f * dt;
            auto hit = worldC.SweepCapsule(pos, R, HH, delta);
            pos = hit.position;
            if (hit.ceiling)  vel.y = std::min(vel.y, 0.0f);
            if (hit.grounded) vel.y = std::max(vel.y, 0.0f);
            minX = std::min(minX, pos.x);
        }
        CHECK(minX > 2.0f, "no lateral teleport from ceiling tip phantom");
        CHECK(std::fabs(pos.y - (1.0f + HH)) < 0.1f, "returned to the floor");
    }

    std::printf("=== CeilSteep C7: closing wedge pinch - blocked, no clip-through ===\n");
    {
        // Свод 45° опускается до пола: pinch в углу. Ходок, зажатый в
        // сужающийся клин, обязан стопиться (jam-revert + hitX), а не
        // продавливаться сквозь геометрию.
        //   y=2: C B      C=(1,2) ceilingDownRight: кромка (1,3)->(2,2)
        //   y=0: B B      пол top=2?? возьмём пол y=1 (top 2):
        Tilemap mapW(ts);
        mapW.LoadFromGrid({
            {0,8,1},
            {1,1,1},
        });
        PhysicsWorld worldW;
        TilemapCollider tmcW;
        tmcW.tilemap    = &mapW;
        tmcW.gameObject = &mapW;
        worldW.Register(&tmcW);

        // Пол top y=1, кромка y = 3-x (тайл (1,1) span y[1,2]: кромка
        // (1,2)->(2,1)) - pinch в (2,1). Капсула r=0.2 hh=0.3 (высота 1.0)
        // помещается при зазоре >= 1.0: x <= 1.0+... зазор(x)=2-x-... =
        // кромка(x)-1 = 1-x+1 = 2-x... подберём старт слева.
        Vec2 pos{ 0.55f, 1.0f + 0.3f };
        Vec2 vel{ 0, 0 };
        bool grounded = false;
        bool sawWall = false;
        float maxX = pos.x;
        for (int i = 0; i < 200; ++i) {
            vel.x = 1.5f;
            if (!grounded) vel.y -= 25.0f * dt;
            else           vel.y = 0.0f;
            auto hit = worldW.SweepCapsule(pos, 0.2f, 0.3f, vel * dt,
                                           nullptr, false,
                                           grounded ? 0.2f : 0.0f);
            pos = hit.position;
            if (hit.hitWall) { sawWall = true; vel.x = 0; }
            if (hit.grounded || hit.ceiling) vel.y = 0;
            grounded = hit.grounded;
            maxX = std::max(maxX, pos.x);
        }
        CHECK(sawWall, "pinch reported as wall (jam)");
        CHECK(maxX < 2.0f, "walker did not clip through the pinch corner");
        CHECK(pos.y > 0.5f && pos.y < 2.5f, "walker stayed in the cave");
    }

    std::printf("=== CeilSteep S5: AABB vs steep - no soft wall, no catapult ===\n");
    {
        Vec2 pos{ 2.5f, 1.0f + 0.45f };
        Vec2 vel{ 3.0f, 0.0f };
        float maxY = 0.0f;
        for (int i = 0; i < 200; ++i) {
            if (vel.y > -10.0f) vel.y -= 25.0f * dt;
            auto hit = worldS.SweepAABB(pos, { 0.45f, 0.45f }, vel * dt);
            pos = hit.position;
            if (hit.hitWall) vel.x = 0;
            if (hit.grounded || hit.ceiling) vel.y = 0;
            maxY = std::max(maxY, pos.y);
        }
        // AABB-путь без angle-лимита (вертикальные контакты) - тело
        // взбирается по steep на плато и стопится стенкой в конце. Главное:
        // нет одношагового телепорта и туннеля. Раньше пустая половина
        // steepHigh давала невидимую стенку на границе клетки (x=4) -
        // подъём останавливался; теперь проверяем, что тело реально
        // забралось на плато.
        CHECK(maxY < 3.0f + 0.45f + 0.15f, "AABB never above the plateau level");
        CHECK(pos.x > 5.0f && pos.x < 6.0f,
              "AABB climbed onto the plateau and stopped at the end wall");
        CHECK(pos.y > 1.0f, "AABB never fell through the terrain");
    }

    std::printf("=== CeilSteep S6: ledge stance at plateau edge over steep ===\n");
    {
        // Стойка на краю плато (5,2) со свисанием влево над steep-стеком
        // (default 45-лимит). Раньше corner-редирект мерял sd по
        // БЕСКОНЕЧНОЙ плоскости steep-соседа (cap за вершиной сегмента) -
        // pen раздувалась 22x, not-floor нормаль сбивала тело вниз.
        Vec2 pos{ 4.95f, 3.0f + HH + 0.01f };
        Vec2 vel{ 0, 0 };
        bool grounded = false;
        int groundedFrames = 0;
        const float startX = pos.x;
        for (int i = 0; i < 180; ++i) {
            if (!grounded) vel.y -= 25.0f * dt;
            else           vel.y = 0.0f;
            auto hit = worldS.SweepCapsule(pos, R, HH, { 0.0f, vel.y * dt },
                                           nullptr, false,
                                           grounded ? 0.4f : 0.0f);
            pos = hit.position;
            if (hit.grounded) vel.y = 0;
            grounded = hit.grounded;
            if (i > 40 && grounded) groundedFrames++;
        }
        CHECK(groundedFrames > 100, "ledge stance held over the steep ramp");
        CHECK(std::fabs(pos.x - startX) < 0.05f, "no kick off the plateau edge");
    }

    std::printf("=== CeilSteep RB1: dynamic box contained by roof over cave ===\n");
    {
        // Крыша над ceiling-сводом: deep-embed escape раньше выкидывал бокс
        // ВВЕРХ сквозь крышу (низ "закрыт" верхним краем свода). Теперь
        // escape chained вниз через свод обратно в пещеру.
        //   y=4: B B B B    крыша
        //   y=3: B C . .    C=(1,3) ceilingDownRight (кромка (1,4)->(2,3))
        //   y=0: B B B B    пол
        Tilemap mapR(ts);
        mapR.LoadFromGrid({
            {1,1,1,1},
            {1,8,0,0},
            {0,0,0,0},
            {0,0,0,0},
            {1,1,1,1},
        });
        PhysicsWorld worldR;
        TilemapCollider tmcR;
        tmcR.tilemap    = &mapR;
        tmcR.gameObject = &mapR;
        worldR.Register(&tmcR);

        GameObject go;
        go.transform.SetPosition({ 1.7f, 1.6f });
        auto* col = go.AddComponent<BoxCollider>(Vec2{ 0.3f, 0.3f });
        col->isTrigger = false;
        col->friction  = 0.0f;
        auto* rb = go.AddComponent<Rigidbody2D>();
        rb->restitution = 0.0f;
        rb->velocity = { 0.0f, 40.0f };
        worldR.Register(col);

        float maxY = 0.0f;
        for (int i = 0; i < 150; ++i) {
            worldR.Step(1.0f / 50.0f);
            maxY = std::max(maxY, go.transform.position().y);
        }
        CHECK(maxY < 5.0f, "box never escaped above the roof");
        CHECK(go.transform.position().y < 4.0f, "box ended back inside the cave");
    }
}
