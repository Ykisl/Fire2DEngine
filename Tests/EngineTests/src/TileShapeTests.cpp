// TileShape: surface-height таблица + edge-solid-interval + классификаторы.
// Чистые дроби (0/0.5/1/2/-1) -> точное float-равенство безопасно.
#include "TestHarness.h"
#include "Suites.h"
#include <Fire2D/Tilemap/TileShape.h>

using Fire2D::TileShape;

namespace {
struct H { float l, r; };
H Heights(TileShape s) { H h; Fire2D::TileShape_SurfaceHeights(s, h.l, h.r); return h; }
struct Iv { float lo, hi; };
Iv Edge(TileShape s, int side) { Iv v; Fire2D::TileShape_EdgeSolidInterval(s, side, v.lo, v.hi); return v; }
}

void RunTileShapeTests() {
    Test::Suite s("TileShape");

    // --- SurfaceHeights known table ---
    auto h = Heights(TileShape::Box);                   CHECK(h.l == 1.0f && h.r == 1.0f);
    h = Heights(TileShape::SlopeUpRight);               CHECK(h.l == 0.0f && h.r == 1.0f);
    h = Heights(TileShape::SlopeUpLeft);                CHECK(h.l == 1.0f && h.r == 0.0f);
    h = Heights(TileShape::SlopeUpRightLow);            CHECK(h.l == 0.0f && h.r == 0.5f);
    h = Heights(TileShape::SlopeUpRightHigh);           CHECK(h.l == 0.5f && h.r == 1.0f);
    h = Heights(TileShape::SlopeUpLeftLow);             CHECK(h.l == 0.5f && h.r == 0.0f);
    h = Heights(TileShape::SlopeUpLeftHigh);            CHECK(h.l == 1.0f && h.r == 0.5f);
    // Steep выходят за [0,1].
    h = Heights(TileShape::SlopeUpRightSteepLow);       CHECK(h.l == 0.0f && h.r == 2.0f);
    h = Heights(TileShape::SlopeUpRightSteepHigh);      CHECK(h.l == -1.0f && h.r == 1.0f);
    h = Heights(TileShape::SlopeUpLeftSteepLow);        CHECK(h.l == 2.0f && h.r == 0.0f);
    h = Heights(TileShape::SlopeUpLeftSteepHigh);       CHECK(h.l == 1.0f && h.r == -1.0f);
    // Ceiling.
    h = Heights(TileShape::CeilingDownRight);           CHECK(h.l == 1.0f && h.r == 0.0f);
    h = Heights(TileShape::CeilingDownLeft);            CHECK(h.l == 0.0f && h.r == 1.0f);

    // --- классификаторы ---
    CHECK(!Fire2D::TileShape_IsCeiling(TileShape::Box));
    CHECK(!Fire2D::TileShape_IsCeiling(TileShape::SlopeUpRight));
    CHECK(Fire2D::TileShape_IsCeiling(TileShape::CeilingDownRight));
    CHECK(Fire2D::TileShape_IsCeiling(TileShape::CeilingDownLeftHigh));

    CHECK(!Fire2D::TileShape_IsFloorSlope(TileShape::Box));
    CHECK(!Fire2D::TileShape_IsFloorSlope(TileShape::CeilingDownRight));
    CHECK(Fire2D::TileShape_IsFloorSlope(TileShape::SlopeUpRight));
    CHECK(Fire2D::TileShape_IsFloorSlope(TileShape::SlopeUpRightSteepHigh));

    CHECK(!Fire2D::TileShape_IsSlope(TileShape::Box));
    CHECK(Fire2D::TileShape_IsSlope(TileShape::SlopeUpLeft));
    CHECK(Fire2D::TileShape_IsSlope(TileShape::CeilingDownRight));

    CHECK(!Fire2D::TileShape_IsSteep(TileShape::SlopeUpRight));
    CHECK(Fire2D::TileShape_IsSteep(TileShape::SlopeUpRightSteepLow));
    CHECK(Fire2D::TileShape_IsSteep(TileShape::SlopeUpLeftSteepHigh));
    CHECK(!Fire2D::TileShape_IsSteep(TileShape::CeilingDownRight));

    // --- EdgeSolidInterval (side: -1 left uses hL, +1 right uses hR) ---
    auto v = Edge(TileShape::Box, -1);            CHECK(v.lo == 0.0f && v.hi == 1.0f);
    v = Edge(TileShape::Box, +1);                 CHECK(v.lo == 0.0f && v.hi == 1.0f);
    // Floor slope: solid [0, h].
    v = Edge(TileShape::SlopeUpRight, +1);        CHECK(v.lo == 0.0f && v.hi == 1.0f);
    v = Edge(TileShape::SlopeUpRight, -1);        CHECK(v.lo == 0.0f && v.hi == 0.0f);
    // Steep клампит h>1 -> 1, h<0 -> 0.
    v = Edge(TileShape::SlopeUpRightSteepLow, +1); CHECK(v.lo == 0.0f && v.hi == 1.0f); // h=2 clamp 1
    v = Edge(TileShape::SlopeUpRightSteepHigh, -1);CHECK(v.lo == 0.0f && v.hi == 0.0f); // h=-1 clamp 0
    // Ceiling: solid [h, 1].
    v = Edge(TileShape::CeilingDownRight, -1);    CHECK(v.lo == 1.0f && v.hi == 1.0f); // hL=1
    v = Edge(TileShape::CeilingDownRight, +1);    CHECK(v.lo == 0.0f && v.hi == 1.0f); // hR=0

    // --- HighSide ---
    CHECK(Fire2D::TileShape_HighSide(TileShape::Box) == 0);
    CHECK(Fire2D::TileShape_HighSide(TileShape::SlopeUpRight) == +1);
    CHECK(Fire2D::TileShape_HighSide(TileShape::SlopeUpLeft) == -1);
}
