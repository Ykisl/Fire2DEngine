// Raycast против Tilemap (grid-DDA): box-тайлы, slope-клинья, нижняя
// грань, старт внутри solid'а, merge с обычными колайдерами в RaycastAll.

#include "TestUtil.h"

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {

std::shared_ptr<Tileset> MakeRayTileset() {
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
    return ts;
}

bool Near(float a, float b, float tol = 0.01f) { return std::fabs(a - b) < tol; }

} // namespace

void RunRaycastTilemapTests() {
    auto ts = MakeRayTileset();

    // Карта: пол y=0 (top=1), стена-колонна x=6 (rows 1-2), 45-склон (3,1),
    // плавающий box (1,4) (низ y=4).
    //   y=4: . F . . . . .       F=(1,4) box
    //   y=2: . . . . . . W
    //   y=1: . . . S . . W       S=(3,1) upRight 45 (1.0->2.0)
    //   y=0: B B B B B B B
    Tilemap map(ts);
    map.LoadFromGrid({
        {0,1,0,0,0,0,0},
        {0,0,0,0,0,0,0},
        {0,0,0,0,0,0,1},
        {0,0,0,2,0,0,1},
        {1,1,1,1,1,1,1},
    });
    PhysicsWorld world;
    TilemapCollider tmc;
    tmc.tilemap    = &map;
    tmc.gameObject = &map;
    world.Register(&tmc);

    std::printf("=== Raycast R1: horizontal ray into a tile wall ===\n");
    {
        auto hit = world.Raycast({ 2.0f, 1.5f }, { 1.0f, 0.0f }, 50.0f);
        CHECK(hit.collider == &tmc, "wall hit reports TilemapCollider");
        // Склон (3,1): поверхность y=x-2; на y=1.5 поверхность в x=3.5.
        CHECK(Near(hit.point.x, 3.5f) && Near(hit.point.y, 1.5f),
              "hit point on the 45 surface");
        CHECK(Near(hit.normal.x, -0.7071f, 0.02f) && Near(hit.normal.y, 0.7071f, 0.02f),
              "45-slope surface normal");
        CHECK(Near(hit.distance, 1.5f), "distance along the ray");
    }

    std::printf("=== Raycast R2: vertical ray down into the floor ===\n");
    {
        auto hit = world.Raycast({ 1.5f, 3.0f }, { 0.0f, -1.0f }, 50.0f);
        CHECK(hit.collider == &tmc, "floor hit");
        CHECK(Near(hit.point.y, 1.0f), "hit at floor top y=1");
        CHECK(Near(hit.normal.x, 0.0f) && Near(hit.normal.y, 1.0f),
              "floor normal (0,1)");
    }

    std::printf("=== Raycast R3: wall column + maxDistance cutoff ===\n");
    {
        auto hit = world.Raycast({ 4.5f, 2.5f }, { 1.0f, 0.0f }, 50.0f);
        CHECK(hit.collider == &tmc && Near(hit.point.x, 6.0f),
              "ray hits the column left face");
        CHECK(Near(hit.normal.x, -1.0f) && Near(hit.normal.y, 0.0f),
              "column face normal (-1,0)");
        auto miss = world.Raycast({ 4.5f, 2.5f }, { 1.0f, 0.0f }, 1.0f);
        CHECK(!miss.collider, "maxDistance cuts the hit off");
    }

    std::printf("=== Raycast R4: ray passes through slope air part ===\n");
    {
        // Луч над поверхностью склона (через воздух клетки (3,1)) до колонны.
        auto hit = world.Raycast({ 2.0f, 1.9f }, { 1.0f, 0.0f }, 50.0f);
        // Поверхность на y=1.9 в x=3.9 - луч задевает склон у вершины.
        CHECK(hit.collider == &tmc && Near(hit.point.x, 3.9f),
              "grazing ray still hits near the apex");
        auto above = world.Raycast({ 2.0f, 2.5f }, { 1.0f, 0.0f }, 50.0f);
        CHECK(above.collider == &tmc && Near(above.point.x, 6.0f),
              "ray above the apex flies to the column");
    }

    std::printf("=== Raycast R5: floating box underside ===\n");
    {
        auto hit = world.Raycast({ 1.5f, 2.5f }, { 0.0f, 1.0f }, 50.0f);
        CHECK(hit.collider == &tmc && Near(hit.point.y, 4.0f),
              "upward ray hits floating box bottom");
        CHECK(Near(hit.normal.x, 0.0f) && Near(hit.normal.y, -1.0f),
              "underside normal (0,-1)");
    }

    std::printf("=== Raycast R6: origin inside solid - t=0 blocked ===\n");
    {
        auto hit = world.Raycast({ 1.5f, 0.5f }, { 1.0f, 0.0f }, 50.0f);
        CHECK(hit.collider == &tmc && hit.distance == 0.0f,
              "ray from inside the floor blocked at t=0");
        // Внутри клетки склона, но НАД поверхностью - не inside: луч вверх
        // уходит в небо без попадания (не блокируется на t=0).
        auto air = world.Raycast({ 3.2f, 1.8f }, { 0.0f, 1.0f }, 50.0f);
        CHECK(!air.collider, "slope-cell air is not inside-solid");
    }

    std::printf("=== Raycast R7: diagonal DDA + negative direction ===\n");
    {
        auto hit = world.Raycast({ 5.5f, 3.5f }, { -1.0f, -1.0f }, 50.0f);
        CHECK(hit.collider == &tmc, "diagonal ray hits");
        // Луч (нормализованный (-0.707,-0.707)) из (5.5,3.5): склон (3,1)
        // поверхность y=x-2 пересекается в x=3.5... проверим что точка
        // лежит либо на склоне либо на полу и до неё разумная дистанция.
        CHECK(hit.point.y > 0.9f && hit.point.y < 2.1f, "diagonal hit in terrain band");
    }

    std::printf("=== Raycast R8: RaycastAll merges tiles + regular colliders ===\n");
    {
        // Обычный box-collider между лучом и стеной-колонной.
        GameObject obstacle;
        obstacle.transform.SetPosition({ 5.0f, 2.5f });
        auto* box = obstacle.AddComponent<BoxCollider>(Vec2{ 0.5f, 0.5f });
        box->isTrigger = false;
        world.Register(box);

        auto all = world.RaycastAll({ 4.2f, 2.5f }, { 1.0f, 0.0f }, 50.0f);
        CHECK(all.size() == 2, "RaycastAll: box + tilemap");
        if (all.size() == 2) {
            CHECK(all[0].collider == box, "nearest hit is the box collider");
            CHECK(all[1].collider == &tmc, "tilemap hit sorted after");
            CHECK(all[0].distance < all[1].distance, "sorted by distance");
        }
        auto nearest = world.Raycast({ 4.2f, 2.5f }, { 1.0f, 0.0f }, 50.0f);
        CHECK(nearest.collider == box, "Raycast returns nearest (box)");
        world.Unregister(box);
    }

    std::printf("=== Raycast R9: upLeft mirror + 22.5 slope ===\n");
    {
        //   y=1: . L . . J .    L=(1,1) upLeft (2.0->1.0), J=(4,1) upRightLow
        //   y=0: B B B B B B
        Tilemap mapM(ts);
        mapM.LoadFromGrid({
            {0,3,0,0,4,0},
            {1,1,1,1,1,1},
        });
        PhysicsWorld worldM;
        TilemapCollider tmcM;
        tmcM.tilemap    = &mapM;
        tmcM.gameObject = &mapM;
        worldM.Register(&tmcM);

        // upLeft (1,1): поверхность от (1,2) до (2,1): y = 3 - x.
        // Горизонтальный луч на y=1.5 слева упирается... поверхность в x=1.5.
        auto hit = worldM.Raycast({ 0.2f, 1.5f }, { 1.0f, 0.0f }, 50.0f);
        CHECK(Near(hit.point.x, 1.0f), "upLeft: hits the left vertical face");
        CHECK(Near(hit.normal.x, -1.0f), "upLeft high-side face normal");
        // Сверху вниз на x=1.5: поверхность y=1.5.
        auto down = worldM.Raycast({ 1.5f, 3.0f }, { 0.0f, -1.0f }, 50.0f);
        CHECK(Near(down.point.y, 1.5f), "upLeft: surface hit from above");
        CHECK(Near(down.normal.x, 0.7071f, 0.02f) && Near(down.normal.y, 0.7071f, 0.02f),
              "upLeft surface normal");
        // 22.5 Low (4,1): поверхность от (4,1) до (5,1.5): y = 1 + (x-4)*0.5.
        auto low = worldM.Raycast({ 4.5f, 3.0f }, { 0.0f, -1.0f }, 50.0f);
        CHECK(Near(low.point.y, 1.25f), "22.5 Low: surface hit");
    }

    std::printf("=== Raycast R10: RaycastWhere predicate skips tilemap ===\n");
    {
        auto hit = world.RaycastWhere({ 2.0f, 1.5f }, { 1.0f, 0.0f }, 50.0f, false,
            [&](Collider* c) { return c != static_cast<Collider*>(&tmc); });
        CHECK(!hit.collider, "predicate filters the tilemap out");
    }

    std::printf("=== Raycast R11: default (infinity) maxDistance works ===\n");
    {
        // Регрессия: (int)(inf) - UB, maxSteps вырождался в 4 - карта
        // "исчезала" дальше 4 клеток при дефолтной дистанции Raycast'а.
        auto hit = world.Raycast({ 0.2f, 2.5f }, { 1.0f, 0.0f });   // default dist
        CHECK(hit.collider == &tmc && Near(hit.point.x, 6.0f),
              "default-distance ray reaches the wall 6 cells away");
        auto up = world.Raycast({ 1.5f, 1.5f }, { 0.0f, 1.0f });
        CHECK(up.collider == &tmc && Near(up.point.y, 4.0f),
              "default-distance vertical ray hits floating box");
    }

    std::printf("=== Raycast R12: rays missing the map terminate cleanly ===\n");
    {
        // Луч от карты прочь + огромная конечная дистанция: bounds-клип
        // отсекает обход (раньше - миллиарды DDA-шагов или int-overflow).
        auto away = world.Raycast({ 3.0f, 6.0f }, { 0.0f, 1.0f }, 1.0e9f);
        CHECK(!away.collider, "ray pointing away from the map - clean miss");
        auto side = world.Raycast({ -5.0f, 2.5f }, { -1.0f, 0.0f });
        CHECK(!side.collider, "ray leaving the map sideways - clean miss");
        auto from_far = world.Raycast({ -1000.0f, 0.5f }, { 1.0f, 0.0f }, 1.0e9f);
        CHECK(from_far.collider == &tmc && Near(from_far.point.x, 0.0f),
              "ray from far away still hits the map edge");
    }

    std::printf("=== Raycast R13: exact-corner 45 ray - exposed face normal ===\n");
    {
        // 45°-луч из центра клетки идёт ровно через углы сетки. Вход в
        // solid-колонну точно в угол (2,2) пересекает две грани на одном t:
        // раньше тай-брейк брал нижнюю (закопанную под (2,1)) грань -
        // normal (0,-1) от удара в вертикальную стену. Теперь подсказка от
        // оси DDA-входа выбирает лицевую грань (-1,0).
        Tilemap mapW(ts);
        mapW.LoadFromGrid({
            {0,0,1},
            {0,0,1},
            {0,0,1},
            {0,0,1},
        });
        PhysicsWorld worldW;
        TilemapCollider tmcW;
        tmcW.tilemap    = &mapW;
        tmcW.gameObject = &mapW;
        worldW.Register(&tmcW);

        auto hit = worldW.Raycast({ 0.5f, 0.5f }, { 1.0f, 1.0f }, 50.0f);
        CHECK(hit.collider == &tmcW, "corner-entry ray hits the column");
        CHECK(Near(hit.point.x, 2.0f) && Near(hit.point.y, 2.0f),
              "hit exactly at the grid corner");
        CHECK(Near(hit.normal.x, -1.0f) && Near(hit.normal.y, 0.0f),
              "corner hit returns the exposed wall-face normal");
    }

    std::printf("=== Raycast R14: origin on slope surface - upward probe free ===\n");
    {
        // Floor snap ставит контакт точно на поверхность склона. Проба
        // вверх (headroom/LOS) с точки ровно на поверхности не должна
        // блокироваться ложным t=0; проба ВНИЗ (в solid) - блокируется.
        auto up = world.Raycast({ 3.5f, 1.5f }, { 0.0f, 1.0f }, 50.0f);
        CHECK(!up.collider || up.distance > 0.5f,
              "upward probe from slope surface is not blocked at t=0");
        auto down = world.Raycast({ 3.5f, 1.5f }, { 0.0f, -1.0f }, 50.0f);
        CHECK(down.collider == &tmc && down.distance == 0.0f,
              "downward probe into the slope blocked at t=0");
    }
}
