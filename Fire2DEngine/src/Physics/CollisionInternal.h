#pragma once

// Internal shared API между PhysicsWorld.cpp / Narrowphase.cpp / Queries.cpp.
// НЕ в include/ — это implementation detail.

#include "Fire2D/Math/Rect.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Physics/Contact.h"
#include "Fire2D/Physics/PhysicsWorld.h"

namespace Fire2D::detail {
using namespace Math;

// OBB — oriented bounding box. axisX/axisY — unit-векторы локальной системы.
struct OBB {
    Vec2 center;
    Vec2 halfSize;
    Vec2 axisX;   // (cos, sin)
    Vec2 axisY;   // (-sin, cos) — перпендикуляр
};

OBB MakeOBB(const class BoxCollider* b);

// Проекция OBB на ось. Возвращает (min, max) по этой оси.
void ProjectOBB(const OBB& b, Vec2 axis, float& outMin, float& outMax);

// --- Boolean overlap-тесты (для Overlap-запросов). Без contact-info. ----
bool CircleCircle(Vec2 ca, float ra, Vec2 cb, float rb);
bool OBBOBB     (const OBB& a, const OBB& b);
bool CircleOBB  (Vec2 cc, float cr, const OBB& b);
bool OBBRect    (const OBB& b, Rect queryBox);

// --- Contact manifold (для collision resolve) ----
// Convention: normal a→b (push direction).
//
// Manifold возвращает 0..2 точек. Для CircleCircle/CircleOBB всегда ≤1.
// Для OBB-OBB face-face — может быть 2 (на краях зоны касания); face-vertex
// или vertex-vertex — 1. Multiple points критичны для angular dynamics:
// без них face-on-face контакт даёт friction в одной точке посередине,
// которая совпадает с осью вращения для лежащего бокса — friction не видит
// касательное скольжение corner'ов, не создаёт counter-torque, и бокс
// крутится вечно.
constexpr int kMaxContactsPerPair = 2;

int CircleCircleContact(Vec2 ca, float ra, Vec2 cb, float rb,
                         Contact out[kMaxContactsPerPair]);
int OBBOBBContact      (const OBB& a, const OBB& b,
                         Contact out[kMaxContactsPerPair]);
// circleIsA = true если в pair (a, b) circle — это a; нужно для правильного
// направления normal.
int CircleOBBContact   (Vec2 cc, float cr, const OBB& b,
                         Contact out[kMaxContactsPerPair], bool circleIsA);

// Dispatch: возвращает количество contact points (0..2) для пары
// колайдеров любых типов. Заполняет out[i].a/b/normal/penetration/point.
int TestContact(class Collider* a, class Collider* b,
                 Contact out[kMaxContactsPerPair]);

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
