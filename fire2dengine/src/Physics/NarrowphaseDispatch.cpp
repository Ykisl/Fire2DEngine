// Narrowphase: dispatch по типам коллайдеров.
// - TestContact(a, b) - пара реальных Collider'ов любых типов
// - AABBVsColliderContact - синтетический движущийся AABB (SweepAABB)
// - CapsuleVsColliderContact - синтетическая vertical capsule (SweepCapsule):
//   body OBB + 2 cap circles

#include "Fire2D/Physics/BoxCollider.h"
#include "Fire2D/Physics/CircleCollider.h"
#include "Fire2D/Physics/Collider.h"
#include "Fire2D/Physics/PolygonCollider.h"
#include "Physics/CollisionInternal.h"
#include "Physics/NarrowphaseInternal.h"

#include <vector>

namespace Fire2D::detail {
using namespace Math;

int TestContact(Collider* a, Collider* b, Contact out[kMaxContactsPerPair]) {
    auto* ca = dynamic_cast<CircleCollider*>(a);
    auto* cb = dynamic_cast<CircleCollider*>(b);
    auto* ba = dynamic_cast<BoxCollider*>(a);
    auto* bb = dynamic_cast<BoxCollider*>(b);
    auto* pa = dynamic_cast<PolygonCollider*>(a);
    auto* pb = dynamic_cast<PolygonCollider*>(b);
    int n = 0;

    // Lazy world-vertices buffers (poly или OBB-as-poly).
    std::vector<Vec2> wvA, wvB;
    Vec2 obbA[4], obbB[4];
    PolygonView viewA{}, viewB{};
    auto FillA = [&]() {
        if (pa) { wvA = pa->WorldVertices(); viewA = { wvA.data(), (int)wvA.size() }; }
        else if (ba) { OBBToVertices(MakeOBB(ba), obbA); viewA = { obbA, 4 }; }
    };
    auto FillB = [&]() {
        if (pb) { wvB = pb->WorldVertices(); viewB = { wvB.data(), (int)wvB.size() }; }
        else if (bb) { OBBToVertices(MakeOBB(bb), obbB); viewB = { obbB, 4 }; }
    };

    if      (ca && cb) n = CircleCircleContact(ca->WorldCenter(), ca->EffectiveRadius(),
                                                cb->WorldCenter(), cb->EffectiveRadius(), out);
    // Box-Box - спец fast-path SAT для OBB (быстрее polygon).
    else if (ba && bb) n = OBBOBBContact(MakeOBB(ba), MakeOBB(bb), out);
    // Circle vs Box.
    else if (ca && bb) n = CircleOBBContact(ca->WorldCenter(), ca->EffectiveRadius(),
                                             MakeOBB(bb), out, /*circleIsA=*/true);
    else if (ba && cb) n = CircleOBBContact(cb->WorldCenter(), cb->EffectiveRadius(),
                                             MakeOBB(ba), out, /*circleIsA=*/false);
    // Circle vs Polygon.
    else if (ca && pb) { FillB(); n = CirclePolyContact(ca->WorldCenter(), ca->EffectiveRadius(),
                                                          viewB, out, /*circleIsA=*/true); }
    else if (pa && cb) { FillA(); n = CirclePolyContact(cb->WorldCenter(), cb->EffectiveRadius(),
                                                          viewA, out, /*circleIsA=*/false); }
    // Polygon vs Polygon (включая Polygon-Box через OBB-as-polygon).
    else if ((pa || ba) && (pb || bb)) {
        FillA(); FillB();
        n = PolyPolyContact(viewA, viewB, out);
    }

    for (int i = 0; i < n; ++i) { out[i].a = a; out[i].b = b; }
    return n;
}

int AABBVsColliderContact(Vec2 center, Vec2 halfSize, Collider* b,
                           Contact out[kMaxContactsPerPair])
{
    if (!b) return 0;

    // Синтезируем axis-aligned OBB вокруг AABB. axisX/Y - единичные world-оси.
    OBB ourOBB;
    ourOBB.center   = center;
    ourOBB.halfSize = halfSize;
    ourOBB.axisX    = { 1.0f, 0.0f };
    ourOBB.axisY    = { 0.0f, 1.0f };

    auto* cb = dynamic_cast<CircleCollider*>(b);
    auto* bb = dynamic_cast<BoxCollider*>(b);
    auto* pb = dynamic_cast<PolygonCollider*>(b);
    int n = 0;

    if (cb) {
        // CircleOBBContact: circleIsA=false → normal указывает OBB→Circle.
        // У нас OBB = "a" (наш AABB), Circle = "b" - это и нужно.
        n = CircleOBBContact(cb->WorldCenter(), cb->EffectiveRadius(),
                             ourOBB, out, /*circleIsA=*/false);
    } else if (bb) {
        n = OBBOBBContact(ourOBB, MakeOBB(bb), out);
    } else if (pb) {
        Vec2 obbVerts[4];
        OBBToVertices(ourOBB, obbVerts);
        PolygonView viewA{ obbVerts, 4 };
        std::vector<Vec2> wvB = pb->WorldVertices();
        PolygonView viewB{ wvB.data(), (int)wvB.size() };
        n = PolyPolyContact(viewA, viewB, out);
    }

    for (int i = 0; i < n; ++i) { out[i].a = nullptr; out[i].b = b; }
    return n;
}

int CapsuleVsColliderContact(Vec2 center, float radius, float halfHeight,
                              Collider* b,
                              Contact out[kMaxCapsuleContacts])
{
    if (!b) return 0;

    // Effective halfHeight (Unity semantics): капсула короче радиуса = круг.
    const float effHH     = (halfHeight > radius) ? halfHeight : radius;
    const float bodyHalfY = effHH - radius;

    auto* cb = dynamic_cast<CircleCollider*>(b);
    auto* bb = dynamic_cast<BoxCollider*>(b);
    auto* pb = dynamic_cast<PolygonCollider*>(b);
    if (!cb && !bb && !pb) return 0;

    int n = 0;

    // 1. Body OBB (axis-aligned), если есть вертикальная секция.
    if (bodyHalfY > 1e-6f) {
        OBB bodyOBB;
        bodyOBB.center   = center;
        bodyOBB.halfSize = { radius, bodyHalfY };
        bodyOBB.axisX    = { 1.0f, 0.0f };
        bodyOBB.axisY    = { 0.0f, 1.0f };

        Contact tmp[kMaxContactsPerPair];
        int k = 0;
        if (cb) {
            // normal a→b: a = наш body OBB, b = circle → circleIsA=false.
            k = CircleOBBContact(cb->WorldCenter(), cb->EffectiveRadius(),
                                 bodyOBB, tmp, /*circleIsA=*/false);
        } else if (bb) {
            k = OBBOBBContact(bodyOBB, MakeOBB(bb), tmp);
        } else {
            Vec2 obbVerts[4];
            OBBToVertices(bodyOBB, obbVerts);
            PolygonView viewA{ obbVerts, 4 };
            std::vector<Vec2> wvB = pb->WorldVertices();
            PolygonView viewB{ wvB.data(), (int)wvB.size() };
            k = PolyPolyContact(viewA, viewB, tmp);
        }
        for (int i = 0; i < k && n < kMaxCapsuleContacts; ++i) out[n++] = tmp[i];
    }

    // 2-3. Cap circles. При bodyHalfY == 0 оба совпадают - тестируем один.
    const int capCount = (bodyHalfY > 1e-6f) ? 2 : 1;
    for (int ci = 0; ci < capCount; ++ci) {
        const float capSign = (ci == 0) ? -1.0f : 1.0f;
        const Vec2 capC { center.x, center.y + capSign * bodyHalfY };

        Contact tmp[kMaxContactsPerPair];
        int k = 0;
        if (cb) {
            // a = наш cap circle → передаём его первым (Circle-Circle даёт
            // normal a→b).
            k = CircleCircleContact(capC, radius,
                                    cb->WorldCenter(), cb->EffectiveRadius(), tmp);
        } else if (bb) {
            k = CircleOBBContact(capC, radius, MakeOBB(bb), tmp, /*circleIsA=*/true);
        } else {
            std::vector<Vec2> wvB = pb->WorldVertices();
            PolygonView viewB{ wvB.data(), (int)wvB.size() };
            k = CirclePolyContact(capC, radius, viewB, tmp, /*circleIsA=*/true);
        }
        for (int i = 0; i < k && n < kMaxCapsuleContacts; ++i) out[n++] = tmp[i];
    }

    for (int i = 0; i < n; ++i) { out[i].a = nullptr; out[i].b = b; }
    return n;
}

} // namespace Fire2D::detail
