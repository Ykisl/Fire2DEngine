#pragma once

// Общие утилиты PhysicsTests: CHECK + счётчик failures + tile-мир.
// Headless: PhysicsWorld и Tilemap создаются напрямую, без Scene/окна.

#include <Fire2D/Fire2D.h>
#include <cstdio>
#include <cmath>

namespace TestUtil {

extern int g_Failures;

inline void Check(bool cond, const char* msg) {
    if (!cond) { std::printf("  FAIL: %s\n", msg); ++g_Failures; }
    else       { std::printf("  ok:   %s\n", msg); }
}

// Tileset с одним solid-тайлом id=1 (atlas не нужен - collision использует
// только tileSize + solidity).
inline std::shared_ptr<Fire2D::Tileset> MakeSolidTileset() {
    auto ts = std::make_shared<Fire2D::Tileset>();
    ts->tileSize = 1.0f;
    Fire2D::TileDef def;
    def.uvRect = { 0, 0, 1, 1 };
    def.solid  = true;
    ts->Define(1, def);
    return ts;
}

} // namespace TestUtil

#define CHECK(cond, msg) TestUtil::Check((cond), (msg))

// Test suites (по файлу на подсистему).
void RunTilemapSweepTests();   // capsule/AABB sweep против tile grid
void RunShapeSweepTests();     // capsule/AABB sweep против Box/Circle/Polygon
void RunRigidbodyTests();      // dynamics solver: gravity/restitution/friction/stack
void RunQueryTests();          // Raycast/RaycastAll/Overlap (включая composite)
void RunEdgeCaseTests();       // negative coords, moved tilemap, offset, determinism
void RunSlopeTests();          // TileShape slopes: стояние/ходьба/стыки/22.5°
void RunRaycastTilemapTests(); // Raycast против tile grid (grid-DDA + клинья)
void RunRigidbodyTilemapTests(); // Rigidbody2D vs tilemap (composite narrowphase)
void RunCeilingSteepTests();   // ceiling-склоны + steep 2:1 пары
void RunOneWayTests();         // one-way (jump-through) платформы
