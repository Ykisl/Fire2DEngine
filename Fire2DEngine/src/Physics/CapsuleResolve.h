#pragma once

// ResolveCapsuleMove - generic kinematic resolve-loop для vertical capsule.
// Internal (не в include/). Используется Tilemap::MoveCapsule и
// PhysicsWorld::SweepCapsule (Sweep.cpp).

#include "Fire2D/Math/Constants.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Physics/Contact.h"

#include <algorithm>
#include <cmath>

namespace Fire2D::detail {

// ---------------------------------------------------------------------------
// ResolveCapsuleMove - generic kinematic resolve-loop для vertical capsule
// поверх contact-провайдера. Используется Tilemap::MoveCapsule (контакты от
// tile grid'а) и PhysicsWorld::SweepCapsule (контакты от всех colliders).
//
// CollectFn: int(Vec2 pos, Contact* out, int maxOut) - контакты капсулы
// в позиции pos. Convention narrowphase: normal a→b (ОТ капсулы), pen > 0.
//
// Семантика (отлажена численно, см. Tilemap::MoveCapsule история):
//   - Effective halfHeight = max(halfHeight, radius): капсула короче своего
//     радиуса ведёт себя как капсула-круг (Unity semantics).
//   - Sub-stepping: |delta| нарезается на шаги <= 0.9*radius (до 8) -
//     защита от push-through тонких стен на высокой скорости.
//   - Axis-separated: X-фаза (move + resolve) → Y-фаза. Флаги phase-scoped:
//     hitX только из X-фазы, grounded/ceiling/hitY только из Y-фазы (иначе
//     X-graze угла mid-jump выставлял grounded и убивал прыжок).
//   - Floor-вертикализация: steep-Y contact (|ny| >= cos45°) push'ится чисто
//     вертикально. Для corner contacts - ТОЧНАЯ вертикальная сепарация
//     (sqrt(r² - dx²) по corner-точке), не линеаризация depth/|ny| (она
//     over-push'ила до 41% радиуса при landing на край).
//   - hitX = push почти чисто горизонтальный (|px| >= 0.95) - face contact
//     любого sub-shape (и body, и cap). Диагональные exposed-corner contacts
//     не считаются стеной (corner climb не зануляет velocity.x).
//   - Jam-detection: push противоположный предыдущему (dot < -0.9) = тело
//     зажато (тоннель уже капсулы) - фаза прекращается без вибрации.
//   - Ground probe: если Y-фаза не дала grounded при delta.y <= 0, проверка
//     контакта на probe-окне вниз - стоящее на полу тело остаётся grounded
//     даже при нулевой пенетрации (Unity isGrounded parity).
// ---------------------------------------------------------------------------

struct CapsuleMoveResult {
    Math::Vec2 position { 0.0f, 0.0f };
    Math::Vec2 normal   { 0.0f, 0.0f };   // primary (deepest) contact, surface→body
    bool hit      = false;
    bool hitX     = false;
    bool hitY     = false;
    bool grounded = false;
    bool ceiling  = false;
};

template<typename CollectFn>
CapsuleMoveResult ResolveCapsuleMove(Math::Vec2 center, float radius, float halfHeight,
                                      Math::Vec2 delta, CollectFn&& collect)
{
    using Math::Vec2;
    constexpr float kEps     = Math::GeometryEpsilon;
    constexpr float kFloorNy = 0.70710678f;   // cos(45°)
    constexpr int   kMaxContacts = 32;
    constexpr int   kMaxIters    = 4;
    constexpr int   kMaxSubsteps = 8;

    CapsuleMoveResult r;
    r.position = center;

    const float effHH     = (halfHeight > radius) ? halfHeight : radius;
    const float bodyHalfY = effHH - radius;

    float bestPen = 0.0f;

    // Одна итерация резолва. axis: 0 = X-фаза, 1 = Y-фаза (флаги phase-scoped).
    Vec2 lastPush { 0.0f, 0.0f };
    auto resolveOnce = [&](int axis) -> bool {
        Contact contacts[kMaxContacts];
        const int n = collect(r.position, contacts, kMaxContacts);
        int   bestIdx = -1;
        float topPen  = kEps;
        for (int i = 0; i < n; ++i) {
            if (contacts[i].penetration > topPen) {
                topPen  = contacts[i].penetration;
                bestIdx = i;
            }
        }
        if (bestIdx < 0) return false;

        const Contact& ct = contacts[bestIdx];
        float pushX = -ct.normal.x;
        float pushY = -ct.normal.y;
        float depth = ct.penetration;

        // Floor / ceiling вертикализация с точной corner-сепарацией.
        if (std::fabs(pushY) >= kFloorNy && std::fabs(pushX) > kEps) {
            const bool floor = pushY > 0.0f;
            // Реконструкция cap-центра, контактировавшего с corner-точкой.
            const float capCy = r.position.y + (floor ? -bodyHalfY : bodyHalfY);
            const float dxc   = r.position.x - ct.point.x;
            const float underSq = radius * radius - dxc * dxc;
            bool exact = false;
            if (underSq > kEps * kEps) {
                const float targetDyc = std::sqrt(underSq);
                const float curDyc    = floor ? (capCy - ct.point.y)
                                              : (ct.point.y - capCy);
                const float push = targetDyc - curDyc;
                if (push > 0.0f) {
                    depth = push;
                    exact = true;
                }
            }
            if (!exact) depth = depth / std::fabs(pushY);   // fallback линеаризация
            pushX = 0.0f;
            pushY = floor ? 1.0f : -1.0f;
        }

        // Jam-detection: push противоположен предыдущему - тело зажато между
        // двумя поверхностями (тоннель уже капсулы). Прекращаем фазу, иначе
        // вечный пинг-понг = вибрация.
        if (lastPush.x * pushX + lastPush.y * pushY < -0.9f) return false;
        lastPush = { pushX, pushY };

        r.position.x += pushX * depth;
        r.position.y += pushY * depth;
        r.hit = true;

        if (ct.penetration > bestPen) {
            bestPen  = ct.penetration;
            r.normal = { pushX, pushY };
        }

        if (axis == 0) {
            // X-фаза: только wall-флаг, и только для face-grade горизонтального
            // push'а (диагональный exposed corner = corner climb, не стена).
            if (std::fabs(pushX) >= 0.95f) r.hitX = true;
        } else {
            if (pushY >= kFloorNy)       { r.grounded = true; r.hitY = true; }
            else if (pushY <= -kFloorNy) { r.ceiling  = true; r.hitY = true; }
        }
        return true;
    };

    // Sub-stepping против tunneling'а: шаг <= 0.9*radius.
    const float deltaLen = std::sqrt(delta.x * delta.x + delta.y * delta.y);
    int nSub = 1;
    if (deltaLen > radius * 0.9f && radius > kEps) {
        nSub = (int)std::ceil(deltaLen / (radius * 0.9f));
        if (nSub > kMaxSubsteps) nSub = kMaxSubsteps;
    }
    const Vec2 subDelta { delta.x / (float)nSub, delta.y / (float)nSub };

    for (int s = 0; s < nSub; ++s) {
        // X phase
        r.position.x += subDelta.x;
        lastPush = { 0.0f, 0.0f };
        for (int i = 0; i < kMaxIters; ++i) {
            if (!resolveOnce(0)) break;
        }
        // Y phase
        r.position.y += subDelta.y;
        lastPush = { 0.0f, 0.0f };
        for (int i = 0; i < kMaxIters; ++i) {
            if (!resolveOnce(1)) break;
        }
    }

    // Ground probe: стоящее тело (delta вниз или ноль) с нулевой пенетрацией
    // после идеального resolve всё равно grounded - проверка узкого окна вниз.
    if (!r.grounded && delta.y <= 0.0f) {
        const float probe = std::max(0.005f, radius * 0.05f);
        Contact contacts[kMaxContacts];
        const int n = collect({ r.position.x, r.position.y - probe },
                              contacts, kMaxContacts);
        for (int i = 0; i < n; ++i) {
            if (-contacts[i].normal.y >= kFloorNy &&
                contacts[i].penetration > kEps) {
                r.grounded = true;
                break;
            }
        }
    }

    return r;
}

} // namespace Fire2D::detail
