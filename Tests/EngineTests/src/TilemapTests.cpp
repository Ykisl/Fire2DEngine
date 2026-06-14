// Tilemap (non-physics): GridToWorld/WorldToGrid round-trip + floor semantics,
// chunk storage incl negative coords, LoadFromGrid Y-flip, LoadCSV. Pure-cpu.
#include "TestHarness.h"
#include "Suites.h"
#include <Fire2D/Tilemap/Tilemap.h>
#include <Fire2D/Tilemap/Tileset.h>
#include <Fire2D/Math/Vec2.h>

#include <fstream>
#include <filesystem>
#include <memory>
#include <vector>

using namespace Fire2D;
using Fire2D::Math::Vec2;

namespace {
std::shared_ptr<Tileset> SolidTileset(float tileSize = 1.0f) {
    auto ts = std::make_shared<Tileset>();
    ts->tileSize = tileSize;
    TileDef def; def.uvRect = { 0, 0, 1, 1 }; def.solid = true;
    ts->Define(1, def);
    TileDef air; air.uvRect = { 0, 0, 1, 1 }; air.solid = false;
    ts->Define(2, air);
    return ts;
}
}

void RunTilemapTests() {
    Test::Suite s("Tilemap");

    // ---------- Coordinate round-trip (cell center, floor semantics) ----------
    {
        Tilemap map(SolidTileset(1.0f));
        Vec2 c00 = map.GridToWorld(0, 0);
        CHECK_NEAR(c00.x, 0.5, 1e-6); CHECK_NEAR(c00.y, 0.5, 1e-6);   // cell CENTER

        for (int x = -3; x <= 3; ++x)
            for (int y = -3; y <= 3; ++y) {
                int gx, gy; map.WorldToGrid(map.GridToWorld(x, y), gx, gy);
                CHECK(gx == x && gy == y);                            // round-trip
            }

        int gx, gy;
        map.WorldToGrid(Vec2(0.9f, 0.9f), gx, gy);   CHECK(gx == 0 && gy == 0);
        map.WorldToGrid(Vec2(1.0f, 1.0f), gx, gy);   CHECK(gx == 1 && gy == 1);
        map.WorldToGrid(Vec2(-0.1f, -0.1f), gx, gy); CHECK(gx == -1 && gy == -1); // floor
    }
    {
        Tilemap map(SolidTileset(2.0f));
        Vec2 c = map.GridToWorld(1, 1);
        CHECK_NEAR(c.x, 3.0, 1e-6); CHECK_NEAR(c.y, 3.0, 1e-6);       // tileSize 2
    }

    // ---------- Chunk storage (boundaries + negative coords) ----------
    {
        Tilemap map(SolidTileset());
        CHECK(map.GetTile(5, 5) == 0);               // unset == empty
        map.SetTile(5, 5, 1);   CHECK(map.GetTile(5, 5) == 1);
        map.SetTile(32, 0, 1);  CHECK(map.GetTile(32, 0) == 1);  // chunk boundary (kChunkSize=32)
        map.SetTile(0, 0, 1);   CHECK(map.GetTile(0, 0) == 1);   // different chunk
        map.SetTile(-1, -1, 1); CHECK(map.GetTile(-1, -1) == 1); // negative SplitCoord
        map.SetTile(-33, -33, 1); CHECK(map.GetTile(-33, -33) == 1);
        map.SetTile(5, 5, 0);   CHECK(map.GetTile(5, 5) == 0);   // clear
    }

    // ---------- DefAt / IsSolid ----------
    {
        Tilemap map(SolidTileset());
        map.SetTile(0, 0, 1);   // solid id
        map.SetTile(1, 0, 2);   // non-solid id
        CHECK(map.DefAt(0, 0) != nullptr && map.DefAt(0, 0)->solid);
        CHECK(map.IsSolid(0, 0));
        CHECK(!map.IsSolid(1, 0));     // id=2 registered non-solid
        CHECK(!map.IsSolid(9, 9));     // empty
        CHECK(map.DefAt(9, 9) == nullptr);
    }

    // ---------- LoadFromGrid Y-FLIP (array row 0 = TOP = highest world Y) ----------
    {
        Tilemap map(SolidTileset());
        map.LoadFromGrid({ { 1, 1, 1 },
                           { 2, 0, 1 } });           // 2 rows x 3 cols
        // top row (array idx 0) lands at y = H-1 = 1; bottom row at y = 0
        CHECK(map.GetTile(0, 1) == 1 && map.GetTile(1, 1) == 1 && map.GetTile(2, 1) == 1);
        CHECK(map.GetTile(0, 0) == 2 && map.GetTile(1, 0) == 0 && map.GetTile(2, 0) == 1);
    }

    // ---------- ComputeUsedBounds (chunk-granular) ----------
    {
        Tilemap map(SolidTileset());
        map.SetTile(0, 0, 1);
        Rect b = map.ComputeUsedBounds();
        CHECK_NEAR(b.x, 0.0, 1e-6); CHECK_NEAR(b.y, 0.0, 1e-6);
        CHECK_NEAR(b.width, 32.0, 1e-6); CHECK_NEAR(b.height, 32.0, 1e-6); // 1 tile -> 32x32 chunk
    }

    // ---------- OverlapSolidTiles ----------
    {
        Tilemap map(SolidTileset());
        map.SetTile(2, 2, 1);
        auto hits = map.OverlapSolidTiles(Rect(1.5f, 1.5f, 2.0f, 2.0f));  // covers cell (2,2)
        bool found = false;
        for (auto& h : hits) if (h.first == 2 && h.second == 2) found = true;
        CHECK(found);
        CHECK(map.OverlapSolidTiles(Rect(20, 20, 1, 1)).empty());          // empty area
    }

    // ---------- LoadCSV (filesystem; guard if sandbox restricts I/O) ----------
    {
        std::filesystem::path tmp =
            std::filesystem::temp_directory_path() / "fire2d_tilemap_test.csv";
        std::ofstream of(tmp);
        if (of) {
            of << "1,2,0\n0,1,1\n";
            of.close();
            Tilemap map(SolidTileset());
            CHECK(map.LoadCSV(tmp.string()));
            // same Y-flip as LoadFromGrid: top row at y=1
            CHECK(map.GetTile(0, 1) == 1 && map.GetTile(1, 1) == 2 && map.GetTile(2, 1) == 0);
            CHECK(map.GetTile(0, 0) == 0 && map.GetTile(1, 0) == 1 && map.GetTile(2, 0) == 1);
            std::error_code ec; std::filesystem::remove(tmp, ec);
            Tilemap m2(SolidTileset());
            CHECK(!m2.LoadCSV((std::filesystem::temp_directory_path() /
                               "fire2d_nonexistent_xyz.csv").string()));   // missing file
        }
    }
}
