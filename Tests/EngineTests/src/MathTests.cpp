// Math: Vec2/Vec3 ops+statics, Mathf, Rect (edge-touch). Known-answer.
#include "TestHarness.h"
#include "Suites.h"
#include <Fire2D/Fire2D.h>

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {
constexpr double kPi = 3.14159265358979323846;
void NearVec(Vec2 a, Vec2 b, double eps) { CHECK_NEAR(a.x, b.x, eps); CHECK_NEAR(a.y, b.y, eps); }
}

void RunMathTests() {
    Test::Suite s("Math");

    // ---------- Vec2 instance ----------
    CHECK_NEAR(Vec2(3, 4).Magnitude(), 5.0, 1e-6);
    CHECK_NEAR(Vec2(3, 4).SqrMagnitude(), 25.0, 1e-6);
    NearVec(Vec2(3, 4).Normalized(), Vec2(0.6f, 0.8f), 1e-6);
    NearVec(Vec2(0, 0).Normalized(), Vec2(0, 0), 1e-9);     // zero-guard, no NaN
    { Vec2 v(3, 4); v.Normalize(); NearVec(v, Vec2(0.6f, 0.8f), 1e-6); }
    CHECK(Vec2(1, 2) + Vec2(3, 4) == Vec2(4, 6));
    CHECK(Vec2(3, 4) - Vec2(1, 1) == Vec2(2, 3));
    CHECK(Vec2(2, 3) * 2.0f == Vec2(4, 6));
    CHECK(Vec2(4, 6) / 2.0f == Vec2(2, 3));
    CHECK(2.0f * Vec2(3, 4) == Vec2(6, 8));                 // free operator*
    CHECK(Vec2(5).x == 5 && Vec2(5).y == 5);                // scalar broadcast
    CHECK(Vec2(1, 2) == Vec2(1, 2) && Vec2(1, 2) != Vec2(1, 3));

    // ---------- Vec2 statics ----------
    CHECK_NEAR(Vec2::Distance(Vec2(0, 0), Vec2(3, 4)), 5.0, 1e-6);
    CHECK_NEAR(Vec2::Dot(Vec2(1, 2), Vec2(3, 4)), 11.0, 1e-6);
    CHECK_NEAR(Vec2::Cross(Vec2(1, 0), Vec2(0, 1)), 1.0, 1e-6);    // CCW positive
    CHECK_NEAR(Vec2::Cross(Vec2(0, 1), Vec2(1, 0)), -1.0, 1e-6);
    NearVec(Vec2::Scale(Vec2(2, 3), Vec2(4, 5)), Vec2(8, 15), 1e-6);
    NearVec(Vec2::Min(Vec2(1, 5), Vec2(3, 2)), Vec2(1, 2), 1e-6);
    NearVec(Vec2::Max(Vec2(1, 5), Vec2(3, 2)), Vec2(3, 5), 1e-6);
    // Lerp CLAMPED (contrast Mathf::Lerp).
    NearVec(Vec2::Lerp(Vec2(0, 0), Vec2(10, 0), 0.5f), Vec2(5, 0), 1e-6);
    NearVec(Vec2::Lerp(Vec2(0, 0), Vec2(10, 0), 2.0f), Vec2(10, 0), 1e-6);
    NearVec(Vec2::LerpUnclamped(Vec2(0, 0), Vec2(10, 0), 2.0f), Vec2(20, 0), 1e-6);
    NearVec(Vec2::MoveTowards(Vec2(0, 0), Vec2(10, 0), 3.0f), Vec2(3, 0), 1e-6);
    NearVec(Vec2::MoveTowards(Vec2(0, 0), Vec2(10, 0), 100.0f), Vec2(10, 0), 1e-6);
    NearVec(Vec2::Reflect(Vec2(1, -1), Vec2(0, 1)), Vec2(1, 1), 1e-6);   // bounce off floor
    NearVec(Vec2::ClampMagnitude(Vec2(3, 4), 5.0f), Vec2(3, 4), 1e-6);   // already within
    NearVec(Vec2::ClampMagnitude(Vec2(6, 8), 5.0f), Vec2(3, 4), 1e-6);   // scaled down
    CHECK_NEAR(Vec2::Angle(Vec2(1, 0), Vec2(0, 1)), kPi / 2, 1e-5);
    CHECK_NEAR(Vec2::Angle(Vec2(1, 0), Vec2(-1, 0)), kPi, 1e-5);
    CHECK_NEAR(Vec2::SignedAngle(Vec2(1, 0), Vec2(0, 1)), kPi / 2, 1e-5);   // CCW +
    CHECK_NEAR(Vec2::SignedAngle(Vec2(1, 0), Vec2(0, -1)), -kPi / 2, 1e-5); // CW -

    // ---------- Vec3 ----------
    CHECK_NEAR(Dot(Vec3(1, 2, 3), Vec3(4, 5, 6)), 32.0, 1e-6);
    { Vec3 c = Cross(Vec3(1, 0, 0), Vec3(0, 1, 0)); CHECK(c.x == 0 && c.y == 0 && c.z == 1); }
    CHECK_NEAR(Length(Vec3(2, 3, 6)), 7.0, 1e-6);

    // ---------- Mathf basics ----------
    CHECK_NEAR(Mathf::Abs(-3.5f), 3.5, 1e-6);
    CHECK(Mathf::Sign(5.0f) == 1.0f && Mathf::Sign(-5.0f) == -1.0f && Mathf::Sign(0.0f) == 0.0f);
    CHECK(Mathf::Approximately(1.0f, 1.0f + 1e-8f));
    CHECK(!Mathf::Approximately(1.0f, 1.1f));
    CHECK(Mathf::FloorToInt(2.7f) == 2 && Mathf::FloorToInt(-2.3f) == -3);
    CHECK(Mathf::CeilToInt(2.1f) == 3 && Mathf::CeilToInt(-2.7f) == -2);
    CHECK(Mathf::RoundToInt(2.5f) == 3 && Mathf::RoundToInt(2.4f) == 2); // round-half-away
    CHECK_NEAR(Mathf::Clamp01(-0.5f), 0.0, 1e-9);
    CHECK_NEAR(Mathf::Clamp01(1.5f), 1.0, 1e-9);
    CHECK_NEAR(Mathf::Saturate(2.0f), 1.0, 1e-9);
    CHECK_NEAR(Mathf::SmoothStep(0.0f, 1.0f, 0.5f), 0.5, 1e-6);

    // ---------- Mathf Repeat/PingPong/InverseLerp/Lerp ----------
    CHECK_NEAR(Mathf::Repeat(5.0f, 3.0f), 2.0, 1e-5);
    CHECK_NEAR(Mathf::Repeat(-1.0f, 3.0f), 2.0, 1e-5);     // negative wraps positive
    CHECK_NEAR(Mathf::PingPong(4.0f, 3.0f), 2.0, 1e-5);
    CHECK_NEAR(Mathf::PingPong(6.0f, 3.0f), 0.0, 1e-5);
    CHECK_NEAR(Mathf::InverseLerp(0.0f, 10.0f, 5.0f), 0.5, 1e-6);
    CHECK_NEAR(Mathf::InverseLerp(0.0f, 10.0f, -5.0f), 0.0, 1e-6);  // CLAMPED
    CHECK_NEAR(Mathf::InverseLerp(0.0f, 10.0f, 15.0f), 1.0, 1e-6);  // CLAMPED
    CHECK_NEAR(Mathf::Lerp(0.0f, 10.0f, 2.0f), 20.0, 1e-6);         // UNCLAMPED (reexport)

    // ---------- Mathf angles (radians) ----------
    CHECK_NEAR(Mathf::DeltaAngle(0.0f, (float)(kPi / 2)), kPi / 2, 1e-5);
    CHECK_NEAR(Mathf::DeltaAngle(0.0f, (float)(2 * kPi - 0.1)), -0.1, 1e-4); // shortest path backwards
    CHECK_NEAR(Mathf::MoveTowardsAngle(0.0f, (float)(kPi / 4), (float)kPi),
               kPi / 4, 1e-5);                                       // snaps when within

    // ---------- Rect (Y-up; Contains inclusive, Intersects edge-touch overlaps) ----------
    Rect r(0, 0, 4, 2);
    CHECK(r.Left() == 0 && r.Right() == 4 && r.Bottom() == 0 && r.Top() == 2);
    NearVec(r.Center(), Vec2(2, 1), 1e-6);
    NearVec(r.Size(), Vec2(4, 2), 1e-6);
    CHECK(r.Contains(Vec2(2, 1)));          // interior
    CHECK(r.Contains(Vec2(0, 0)));          // corner inclusive
    CHECK(r.Contains(Vec2(4, 2)));          // far corner inclusive
    CHECK(!r.Contains(Vec2(5, 1)));
    CHECK(!r.Contains(Vec2(-0.001f, 1)));
    // Edge-touch DOES intersect (CLAUDE.md gotcha).
    CHECK(Rect(0, 0, 2, 2).Intersects(Rect(2, 0, 2, 2)));   // shared edge x=2
    CHECK(Rect(0, 0, 2, 2).Intersects(Rect(2, 2, 2, 2)));   // single-corner touch
    CHECK(!Rect(0, 0, 2, 2).Intersects(Rect(2.001f, 0, 2, 2))); // separated
    CHECK(Rect(0, 0, 4, 4).Intersects(Rect(2, 2, 4, 4)));   // overlap
}
