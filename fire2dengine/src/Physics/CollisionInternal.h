#pragma once

// Internal shared API между PhysicsWorld.cpp / Narrowphase.cpp / Queries.cpp.
// НЕ в include/ - это implementation detail.

#include "Fire2D/Math/Constants.h"
#include "Fire2D/Math/Rect.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Physics/Contact.h"
#include "Fire2D/Physics/PhysicsWorld.h"

#include <algorithm>
#include <cmath>

namespace Fire2D::detail {
using namespace Math;

// OBB - oriented bounding box. axisX/axisY - unit-векторы локальной системы.
struct OBB {
    Vec2 center;
    Vec2 halfSize;
    Vec2 axisX;   // (cos, sin)
    Vec2 axisY;   // (-sin, cos) - перпендикуляр
};

OBB MakeOBB(const class BoxCollider* b);

// Проекция OBB на ось. Возвращает (min, max) по этой оси.
void ProjectOBB(const OBB& b, Vec2 axis, float& outMin, float& outMax);

// --- Boolean overlap-тесты (для Overlap-запросов). Без contact-info. ----
bool CircleCircle(Vec2 ca, float ra, Vec2 cb, float rb);
bool OBBOBB     (const OBB& a, const OBB& b);
bool CircleOBB  (Vec2 cc, float cr, const OBB& b);
bool OBBRect    (const OBB& b, Rect queryBox);

// PolygonView - non-owning view на convex polygon vertices в world-space.
// Используется narrowphase для polygon-polygon и circle-polygon. OBB
// конвертируется в PolygonView (4 vertices) чтобы переиспользовать
// poly-poly SAT.
struct PolygonView {
    const Vec2* verts;
    int          count;
};

// --- Contact manifold (для collision resolve) ----
// Convention: normal a→b (push direction).
//
// Manifold возвращает 0..2 точек. Для CircleCircle/CirclePoly всегда ≤1.
// Для OBB-OBB и Poly-Poly face-face - может быть 2 (на краях зоны касания);
// face-vertex или vertex-vertex - 1. Multiple points критичны для angular
// dynamics: без них face-on-face контакт даёт friction в одной точке
// посередине → бокс/полигон не перестаёт вращаться в покое.
constexpr int kMaxContactsPerPair = 2;

int CircleCircleContact(Vec2 ca, float ra, Vec2 cb, float rb,
                         Contact out[kMaxContactsPerPair]);
int OBBOBBContact      (const OBB& a, const OBB& b,
                         Contact out[kMaxContactsPerPair]);
// circleIsA = true если в pair (a, b) circle - это a; нужно для правильного
// направления normal.
int CircleOBBContact   (Vec2 cc, float cr, const OBB& b,
                         Contact out[kMaxContactsPerPair], bool circleIsA);

// Convex polygon vs convex polygon - SAT + Sutherland-Hodgman face clip.
int PolyPolyContact    (const PolygonView& a, const PolygonView& b,
                         Contact out[kMaxContactsPerPair]);
// circle vs convex polygon. circleIsA - circle это `a` в pair.
int CirclePolyContact  (Vec2 cc, float cr, const PolygonView& p,
                         Contact out[kMaxContactsPerPair], bool circleIsA);

// Dispatch: возвращает количество contact points (0..2) для пары
// колайдеров любых типов. Заполняет out[i].a/b/normal/penetration/point.
int TestContact(class Collider* a, class Collider* b,
                 Contact out[kMaxContactsPerPair]);

// AABB-vs-Collider contact (для SweepAABB-style kinematic queries). Снаружи
// нет реального Collider'а для AABB - мы синтезируем axis-aligned OBB и
// диспатчим под тип b (Circle/Box/Polygon). Convention normal a→b: то есть
// направлен ОТ AABB (= a) К b. Caller должен push'ить AABB вдоль -normal *
// penetration чтобы избавиться от overlap'а.
//
// out[i].a == nullptr (нет real Collider'а у AABB), out[i].b == b. Caller
// сам интерпретирует.
int AABBVsColliderContact(Math::Vec2 center, Math::Vec2 halfSize,
                           class Collider* b,
                           Contact out[kMaxContactsPerPair]);

// Capsule-vs-Collider contact (для SweepCapsule). Синтез: body OBB + 2 cap
// circles против b (Circle/Box/Polygon). Convention normal a→b (от капсулы
// К collider'у). out[i].a = nullptr, out[i].b = b. До 6 контактов.
constexpr int kMaxCapsuleContacts = 6;
int CapsuleVsColliderContact(Math::Vec2 center, float radius, float halfHeight,
                              class Collider* b,
                              Contact out[kMaxCapsuleContacts]);

// --- Raycast helpers ---
// Все возвращают t∈[0..maxT] пересечения, либо -1.0f при промахе.
float RayCircle(Vec2 origin, Vec2 dir, Vec2 c, float r);
float RayAABB  (Vec2 origin, Vec2 dir, Rect box);

// Заполняет hit если луч попадает в collider с t∈[0..maxT]. dir должен быть
// нормализован.
bool TestRay(class Collider* c, Vec2 origin, Vec2 dir, float maxT, RaycastHit& out);

// Нормализует in в out, возвращает true если |in| > epsilon.
bool NormalizeDir(Vec2 in, Vec2& out);

} // namespace Fire2D::detail
