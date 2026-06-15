// Step Phase 4: collision resolve - Sequential Impulses (Box2D-style).
//   4a) Pre-compute per-pair constants (r, effective mass, μ, bias) + warm-start.
//   4b) Position iterations (3 passes) - пенетрация пересчитывается live
//       каждую итерацию, что даёт correction'у "распространиться" по стэку.
//   4c) Velocity iterations (8 passes) - нормаль + tangent friction
//       с накопленным jn/jt + Coulomb cone clamp.
//   4d) Save warm-start cache.
//
// Single-pass position correction приводил к stacking instability:
// когда A падает на B на полу, pair (A,B) пушит B вниз → пенетрация
// (B, floor) растёт, но обрабатывается ОДИН раз → B "продавливается"
// в пол на 1 frame, velocity impulse выталкивает обратно - visible
// "долбление" lower-body в floor.

#include "Fire2D/Physics/PhysicsWorld.h"
#include "Fire2D/Physics/Rigidbody2D.h"
#include "Fire2D/Scene/GameObject.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <vector>

namespace Fire2D {
using namespace Math;

void PhysicsWorld::ResolveContacts(std::vector<PairContact>& pairs) {
    // 2D cross product helpers:
    //   cross_zv(scalar ω, Vec2 r) = (-ω·r.y, ω·r.x)   // (0,0,ω) × (r.x,r.y,0)
    //   cross_vv(Vec2 a, Vec2 b)   = a.x·b.y - a.y·b.x // scalar, (a × b).z
    auto Cross_vv = [](Vec2 a, Vec2 b) { return a.x * b.y - a.y * b.x; };
    auto Cross_zv = [](float w, Vec2 r) { return Vec2{ -w * r.y, w * r.x }; };

    constexpr float kSlop    = 0.005f;
    // 0.8 per iter × 3 iter с live-recompute даёт ~99% correction за frame.
    // Live recompute предотвращает over-correction (depth→0 → пропуск iter'а),
    // поэтому можно держать высокий percent без жёсткого jitter'а.
    constexpr float kPercent = 0.8f;

    // 4a) Pre-compute per-pair constants (r vectors, effective masses, μ,
    //      restitution bias). Position correction идёт ниже, но r вычисляются
    //      ОДИН раз: position correction двигает только translation, а r это
    //      contact-offset-from-center, который invariant под translation.
    struct ResolveData {
        PairKey      key;     // для warm-start lookup в m_ContactCache
        GameObject*  goA;
        GameObject*  goB;
        Rigidbody2D* rbA;
        Rigidbody2D* rbB;
        Vec2  rA;
        Vec2  rB;
        Vec2  n;
        Vec2  t;
        float invMA, invMB, invIA, invIB;
        float kn;
        float kt;
        float mu;
        float restitutionBias;
        float jnAcc;          // initialized из warm-start, обновляется в iter'ах
        float jtAcc;
        Vec2  posA0;
        Vec2  posB0;
        float pen0;
    };
    std::vector<ResolveData> resolves;
    resolves.reserve(pairs.size());

    // Count points per pair - для split warm-start impulse'а между точками
    // manifold'а (если у pair'а 2 contact'а, прошлогодний accumulator делим
    // пополам, иначе оба точки применят полный impulse и over-shoot).
    std::map<PairKey, int> pointsPerPair;
    for (const auto& p : pairs) {
        if (p.hasResolve) pointsPerPair[p.key]++;
    }

    for (auto& p : pairs) {
        if (!p.hasResolve) continue;
        const Contact& c = p.contact;
        auto* goA = c.a ? c.a->gameObject : nullptr;
        auto* goB = c.b ? c.b->gameObject : nullptr;
        auto* rbA = goA ? goA->GetComponent<Rigidbody2D>() : nullptr;
        auto* rbB = goB ? goB->GetComponent<Rigidbody2D>() : nullptr;
        const float invMA = rbA ? rbA->InvMass()    : 0.0f;
        const float invMB = rbB ? rbB->InvMass()    : 0.0f;
        const float invIA = rbA ? rbA->InvInertia() : 0.0f;
        const float invIB = rbB ? rbB->InvInertia() : 0.0f;
        if (invMA + invMB <= 0.0f) continue;

        // Ternary с Vec3/Vec2 ambiguous (взаимные implicit конверсии) -
        // склеиваем через Vec2-result явно.
        const Vec2 posA = goA ? Vec2{ goA->transform.position() } : Vec2{ 0, 0 };
        const Vec2 posB = goB ? Vec2{ goB->transform.position() } : Vec2{ 0, 0 };
        const Vec2 rA{ c.point.x - posA.x, c.point.y - posA.y };
        const Vec2 rB{ c.point.x - posB.x, c.point.y - posB.y };

        // Initial velocity at contact (для restitution bias).
        auto VelAtPoint = [&](Rigidbody2D* rb, Vec2 r) -> Vec2 {
            if (!rb) return { 0.0f, 0.0f };
            const Vec2 vr = Cross_zv(rb->angularVelocity, r);
            return { rb->velocity.x + vr.x, rb->velocity.y + vr.y };
        };
        const Vec2 vA0 = VelAtPoint(rbA, rA);
        const Vec2 vB0 = VelAtPoint(rbB, rB);
        const Vec2 rv0{ vB0.x - vA0.x, vB0.y - vA0.y };
        const float vn0 = rv0.x * c.normal.x + rv0.y * c.normal.y;

        Vec2 t{ rv0.x - c.normal.x * vn0, rv0.y - c.normal.y * vn0 };
        const float tLen = std::sqrt(t.x * t.x + t.y * t.y);
        if (tLen > 1e-6f) { t.x /= tLen; t.y /= tLen; }
        else              { t = { -c.normal.y, c.normal.x }; }

        // Static vs kinetic friction со SMOOTH blend (не binary threshold,
        // иначе тело около границы дёргается при численном шуме vrel).
        // tLen = 0 → muScale = 1.5 (static); tLen >= threshold → 1.0 (kinetic).
        // Линейный rampdown даёт continuous поведение, без жёсткого скачка
        // силы friction'а при пересечении границы.
        constexpr float kStaticVtThreshold = 1.0f;  // m/s
        const float blend = (tLen >= kStaticVtThreshold) ? 0.0f
                          : (1.0f - tLen / kStaticVtThreshold);
        const float muScale = 1.0f + 0.5f * blend;  // 1.0 → 1.5

        const float rAn = Cross_vv(rA, c.normal);
        const float rBn = Cross_vv(rB, c.normal);
        const float kn  = (invMA + invMB) + invIA * rAn * rAn + invIB * rBn * rBn;

        const float rAt = Cross_vv(rA, t);
        const float rBt = Cross_vv(rB, t);
        const float kt  = (invMA + invMB) + invIA * rAt * rAt + invIB * rBt * rBt;

        float e = 0.0f;
        if (rbA && rbB)      e = std::min(rbA->restitution, rbB->restitution);
        else if (rbA)        e = rbA->restitution;
        else if (rbB)        e = rbB->restitution;
        constexpr float kVnSlop = 0.5f;
        const float bias = (vn0 < -kVnSlop) ? (-e * vn0) : 0.0f;

        const float muA = c.a ? c.a->friction : 0.0f;
        const float muB = c.b ? c.b->friction : 0.0f;

        // Warm-start: distribute previous-frame accumulated impulse evenly
        // across this frame's manifold points (typically 1 или 2). При новом
        // контакте cache отсутствует → старт с нуля.
        //
        // Friction warm-start умножается на kWarmFrictionScale < 1 чтобы
        // дампить potential drift: без contact-point matching между frames
        // прошлогодний jtAcc может applyться "не в ту точку" нового manifold'а
        // → spurious torque → segment стэка ползёт сам по себе. 0.5×
        // даёт hint solver'у без накопления drift'а.
        constexpr float kWarmFrictionScale = 0.5f;
        float warmJn = 0.0f;
        float warmJt = 0.0f;
        auto cacheIt = m_ContactCache.find(p.key);
        if (cacheIt != m_ContactCache.end()) {
            const int n = pointsPerPair[p.key];
            const float inv = n > 0 ? 1.0f / static_cast<float>(n) : 1.0f;
            warmJn = cacheIt->second.jnAcc * inv;
            warmJt = cacheIt->second.jtAcc * inv * kWarmFrictionScale;
        }

        resolves.push_back({
            p.key, goA, goB, rbA, rbB, rA, rB, c.normal, t,
            invMA, invMB, invIA, invIB,
            kn, kt,
            std::sqrt(muA * muB) * muScale,
            bias,
            warmJn, warmJt,
            posA, posB, c.penetration
        });
    }

    // 4a.5) Apply warm-start impulses ДО первой velocity iteration. Это даёт
    // solver'у "память" о прошлом frame'е - стэки сразу под нагрузкой,
    // а не "проседают" каждый frame обратно к нулю.
    for (auto& r : resolves) {
        if (r.jnAcc == 0.0f && r.jtAcc == 0.0f) continue;
        const Vec2 J{ r.n.x * r.jnAcc + r.t.x * r.jtAcc,
                      r.n.y * r.jnAcc + r.t.y * r.jtAcc };
        if (r.rbA) {
            r.rbA->velocity.x      -= J.x * r.invMA;
            r.rbA->velocity.y      -= J.y * r.invMA;
            r.rbA->angularVelocity -= Cross_vv(r.rA, J) * r.invIA;
        }
        if (r.rbB) {
            r.rbB->velocity.x      += J.x * r.invMB;
            r.rbB->velocity.y      += J.y * r.invMB;
            r.rbB->angularVelocity += Cross_vv(r.rB, J) * r.invIB;
        }
    }

    // 4b) Position iterations - live penetration = pen0 - (ΔB - ΔA)·n.
    // Convention-agnostic (не зависит от того где narrowphase разместил
    // c.point). Stacking propagation: pair (A,B) пушит B → pair (B,floor)
    // на следующей итерации видит увеличенную пенетрацию через accumulated Δ.
    constexpr int kPositionIterations = 3;
    for (int iter = 0; iter < kPositionIterations; ++iter) {
        for (auto& r : resolves) {
            const Vec2 posA = r.goA ? Vec2{ r.goA->transform.position() } : Vec2{ 0, 0 };
            const Vec2 posB = r.goB ? Vec2{ r.goB->transform.position() } : Vec2{ 0, 0 };
            const float dAn = (posA.x - r.posA0.x) * r.n.x + (posA.y - r.posA0.y) * r.n.y;
            const float dBn = (posB.x - r.posB0.x) * r.n.x + (posB.y - r.posB0.y) * r.n.y;
            const float depth = r.pen0 - (dBn - dAn);
            if (depth <= kSlop) continue;

            const float invSum = r.invMA + r.invMB;
            const float correctMag = (depth - kSlop) * kPercent / invSum;
            const Vec2 corr{ r.n.x * correctMag, r.n.y * correctMag };
            if (r.rbA) {
                r.goA->transform.SetPosition(Vec2{ posA.x - corr.x * r.invMA,
                                                    posA.y - corr.y * r.invMA });
            }
            if (r.rbB) {
                r.goB->transform.SetPosition(Vec2{ posB.x + corr.x * r.invMB,
                                                    posB.y + corr.y * r.invMB });
            }
        }
    }

    // 4c) Velocity iterations (Sequential Impulses) --------------------------
    constexpr int kVelocityIterations = 8;
    for (int iter = 0; iter < kVelocityIterations; ++iter) {
        for (auto& r : resolves) {
            auto VelAtPoint = [&](Rigidbody2D* rb, Vec2 arm) -> Vec2 {
                if (!rb) return { 0.0f, 0.0f };
                const Vec2 vr = Cross_zv(rb->angularVelocity, arm);
                return { rb->velocity.x + vr.x, rb->velocity.y + vr.y };
            };
            const Vec2 vA = VelAtPoint(r.rbA, r.rA);
            const Vec2 vB = VelAtPoint(r.rbB, r.rB);
            const Vec2 rv{ vB.x - vA.x, vB.y - vA.y };

            // --- Normal: incremental impulse + accumulated clamp ≥ 0 ---
            // restitutionBias = -e*vn0 >= 0 - это TARGET separating velocity
            // (Box2D convention). Solver сходится к vn_final = +bias (тела
            // расходятся со скоростью e*|vn0|). Знак критичен: `vn + bias`
            // сводил бы к vn = -bias (продолжающееся сближение), которое
            // clamp jnAcc >= 0 превращал в неупругий контакт - restitution
            // не работала вообще (мяч e=0.8 не отскакивал, vy застревал на
            // фиксированной точке -e*g*dt/(1-e) вместо bounce'а).
            const float vn = rv.x * r.n.x + rv.y * r.n.y;
            float lambdaN = -(vn - r.restitutionBias) / r.kn;
            const float newJnAcc = std::max(0.0f, r.jnAcc + lambdaN);
            lambdaN = newJnAcc - r.jnAcc;
            r.jnAcc = newJnAcc;

            const Vec2 Jn{ r.n.x * lambdaN, r.n.y * lambdaN };
            if (r.rbA) {
                r.rbA->velocity.x      -= Jn.x * r.invMA;
                r.rbA->velocity.y      -= Jn.y * r.invMA;
                r.rbA->angularVelocity -= Cross_vv(r.rA, Jn) * r.invIA;
            }
            if (r.rbB) {
                r.rbB->velocity.x      += Jn.x * r.invMB;
                r.rbB->velocity.y      += Jn.y * r.invMB;
                r.rbB->angularVelocity += Cross_vv(r.rB, Jn) * r.invIB;
            }

            if (r.mu <= 0.0f) continue;

            // --- Tangent friction: clamp по μ·jnAcc (накопленный!) ---
            const Vec2 vA2 = VelAtPoint(r.rbA, r.rA);
            const Vec2 vB2 = VelAtPoint(r.rbB, r.rB);
            const Vec2 rv2{ vB2.x - vA2.x, vB2.y - vA2.y };
            const float vt = rv2.x * r.t.x + rv2.y * r.t.y;

            float lambdaT = -vt / r.kt;
            const float maxJt = r.mu * r.jnAcc;
            float newJtAcc = r.jtAcc + lambdaT;
            if (newJtAcc >  maxJt) newJtAcc =  maxJt;
            if (newJtAcc < -maxJt) newJtAcc = -maxJt;
            lambdaT = newJtAcc - r.jtAcc;
            r.jtAcc = newJtAcc;

            const Vec2 Jt{ r.t.x * lambdaT, r.t.y * lambdaT };
            if (r.rbA) {
                r.rbA->velocity.x      -= Jt.x * r.invMA;
                r.rbA->velocity.y      -= Jt.y * r.invMA;
                r.rbA->angularVelocity -= Cross_vv(r.rA, Jt) * r.invIA;
            }
            if (r.rbB) {
                r.rbB->velocity.x      += Jt.x * r.invMB;
                r.rbB->velocity.y      += Jt.y * r.invMB;
                r.rbB->angularVelocity += Cross_vv(r.rB, Jt) * r.invIB;
            }
        }
    }

    // 4d) Save warm-start cache: для каждого pair'а суммируем jnAcc/jtAcc
    //      всех его manifold точек. Старый cache (с парами не в контакте на
    //      этом frame'е) автоматически отбрасывается через replace.
    std::map<PairKey, ContactCache> newCache;
    for (const auto& r : resolves) {
        auto& slot = newCache[r.key];
        slot.jnAcc += r.jnAcc;
        slot.jtAcc += r.jtAcc;
    }
    m_ContactCache = std::move(newCache);
}

} // namespace Fire2D
