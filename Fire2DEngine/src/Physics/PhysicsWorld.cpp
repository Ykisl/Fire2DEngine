// PhysicsWorld — главный тик физики: integrate forces, broadphase, narrowphase
// (через detail::TestContact), collision resolve, OnTrigger*/OnCollision* events.
//
// Collision primitives (CircleCircle/OBBOBB/...) — в Narrowphase.cpp.
// Raycast/Overlap queries и Physics:: namespace — в Queries.cpp.

#include "Fire2D/Physics/PhysicsWorld.h"

#include "Fire2D/Physics/BoxCollider.h"
#include "Fire2D/Physics/CircleCollider.h"
#include "Fire2D/Physics/Collider.h"
#include "Fire2D/Physics/Contact.h"
#include "Fire2D/Physics/Rigidbody2D.h"
#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/Scene/Scene.h"
#include "Physics/CollisionInternal.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace Fire2D {
using namespace Math;

// ===========================================================================
// Collider attach / detach — регистрация в PhysicsWorld активной сцены
// ===========================================================================

void Collider::OnAttach() {
    if (gameObject && gameObject->GetScene()) {
        gameObject->GetScene()->GetPhysics().Register(this);
    }
}

Collider::~Collider() {
    if (gameObject && gameObject->GetScene()) {
        gameObject->GetScene()->GetPhysics().Unregister(this);
    }
}

// ===========================================================================
// Регистрация
// ===========================================================================

void PhysicsWorld::Register(Collider* c) {
    if (!c) return;
    if (std::find(m_Colliders.begin(), m_Colliders.end(), c) != m_Colliders.end()) return;
    m_Colliders.push_back(c);
}

void PhysicsWorld::Unregister(Collider* c) {
    m_Colliders.erase(std::remove(m_Colliders.begin(), m_Colliders.end(), c),
                      m_Colliders.end());

    // Удалить все пары, в которых участвовал c — иначе OnTriggerExit/
    // OnCollisionExit выстрелит с dangling-указателем.
    for (auto it = m_LastContacts.begin(); it != m_LastContacts.end(); ) {
        if (it->a == c || it->b == c) it = m_LastContacts.erase(it);
        else                           ++it;
    }
}

// ===========================================================================
// Broadphase grid management
// ===========================================================================

void PhysicsWorld::SetBroadphaseCellSize(float s) { m_Grid.SetCellSize(s); }

void PhysicsWorld::RebuildGrid() const {
    m_Bounds.clear();
    m_Bounds.reserve(m_Colliders.size());
    for (Collider* c : m_Colliders) m_Bounds.push_back(c->GetBounds());

    m_Grid.Clear();
    for (std::size_t i = 0; i < m_Colliders.size(); ++i) {
        m_Grid.Insert(m_Colliders[i], m_Bounds[i]);
    }
}

// ===========================================================================
// Step — integrate forces → broadphase → narrowphase → resolve → events
// ===========================================================================

void PhysicsWorld::Step(float dt) {
    // --- Cleanup мёртвых ----------------------------------------------------
    for (auto it = m_Colliders.begin(); it != m_Colliders.end(); ) {
        if (!(*it)->gameObject || !(*it)->gameObject->IsAlive()) it = m_Colliders.erase(it);
        else                                                       ++it;
    }

    // --- Phase 1: Integrate forces для всех Rigidbody2D ---------------------
    // Один RB на GameObject; собираем уникальный set.
    std::vector<Rigidbody2D*> rigidbodies;
    rigidbodies.reserve(m_Colliders.size());
    {
        std::unordered_map<GameObject*, Rigidbody2D*> seen;
        for (Collider* c : m_Colliders) {
            if (!c->gameObject) continue;
            if (seen.count(c->gameObject)) continue;
            auto* rb = c->gameObject->GetComponent<Rigidbody2D>();
            if (!rb) continue;
            seen[c->gameObject] = rb;
            rigidbodies.push_back(rb);
        }
    }

    for (Rigidbody2D* rb : rigidbodies) {
        // Lazy inertia compute — пользователь либо задал явно, либо ждёт
        // auto-compute из sibling Circle/Box collider'а.
        if (rb->inertia <= 0.0f) rb->RecomputeInertia();

        if (rb->isKinematic) {
            rb->ClearAccumulators();
            continue;
        }
        // --- Linear integrate (semi-implicit Euler) -------------------------
        Vec2 acc{ rb->AccumForce().x / std::max(rb->mass, 1e-6f),
                   rb->AccumForce().y / std::max(rb->mass, 1e-6f) };
        if (rb->useGravity) {
            acc.x += rb->gravity.x;
            acc.y += rb->gravity.y;
        }
        rb->velocity.x += acc.x * dt;
        rb->velocity.y += acc.y * dt;
        if (rb->linearDrag > 0.0f) {
            const float factor = std::max(0.0f, 1.0f - rb->linearDrag * dt);
            rb->velocity.x *= factor;
            rb->velocity.y *= factor;
        }
        const Vec2 pos = rb->gameObject->transform.position();
        rb->gameObject->transform.SetPosition({
            pos.x + rb->velocity.x * dt,
            pos.y + rb->velocity.y * dt
        });

        // --- Angular integrate ----------------------------------------------
        if (rb->inertia > 0.0f) {
            const float angAcc = rb->AccumTorque() / rb->inertia;
            rb->angularVelocity += angAcc * dt;
            if (rb->angularDrag > 0.0f) {
                const float factor = std::max(0.0f, 1.0f - rb->angularDrag * dt);
                rb->angularVelocity *= factor;
            }
            const float rot = rb->gameObject->transform.rotation();
            rb->gameObject->transform.SetRotation(rot + rb->angularVelocity * dt);
        }

        rb->ClearAccumulators();
    }

    // --- Phase 2: Auto-tune cell size + rebuild grid ------------------------
    if (m_AutoSizeCountdown <= 0) {
        m_Bounds.clear();
        m_Bounds.reserve(m_Colliders.size());
        for (Collider* c : m_Colliders) m_Bounds.push_back(c->GetBounds());
        m_Grid.RecomputeCellSize(m_Bounds);
        m_AutoSizeCountdown = 60;
    } else {
        --m_AutoSizeCountdown;
    }
    RebuildGrid();

    std::unordered_map<Collider*, std::size_t> idx;
    idx.reserve(m_Colliders.size() * 2);
    for (std::size_t i = 0; i < m_Colliders.size(); ++i) idx.emplace(m_Colliders[i], i);

    // --- Phase 3: Collect contacts ------------------------------------------
    // Один pair может породить до 2 contact-точек (manifold для face-on-face
    // OBB-OBB). Каждая точка — свой PairContact с тем же key/triggerness.
    struct PairContact { PairKey key; Contact contact; bool isTrigger; bool hasResolve; };
    std::vector<PairContact> pairs;
    m_Grid.ForEachPair([&](Collider* a, Collider* b) {
        auto ia = idx.find(a);
        auto ib = idx.find(b);
        if (ia == idx.end() || ib == idx.end()) return;
        if (!m_Bounds[ia->second].Intersects(m_Bounds[ib->second])) return;
        Contact cs[detail::kMaxContactsPerPair];
        const int n = detail::TestContact(a, b, cs);
        if (n == 0) return;

        const bool anyTrigger = a->isTrigger || b->isTrigger;
        bool hasResolve = false;
        if (!anyTrigger) {
            auto* rbA = a->gameObject ? a->gameObject->GetComponent<Rigidbody2D>() : nullptr;
            auto* rbB = b->gameObject ? b->gameObject->GetComponent<Rigidbody2D>() : nullptr;
            const float invA = rbA ? rbA->InvMass() : 0.0f;
            const float invB = rbB ? rbB->InvMass() : 0.0f;
            hasResolve = (invA + invB) > 0.0f;
        }
        const PairKey k = MakePair(a, b);
        for (int i = 0; i < n; ++i) {
            pairs.push_back({ k, cs[i], anyTrigger, hasResolve });
        }
    });

    // --- Phase 4: Resolve solid contacts ------------------------------------
    // Sequential Impulses (Box2D-style):
    //   4a) Pre-compute per-pair constants (r, effective mass, μ, bias).
    //   4b) Position iterations (3 passes) — пенетрация пересчитывается
    //       live каждую итерацию, что даёт correction'у "распространиться"
    //       по стэку (top → mid → bottom).
    //   4c) Velocity iterations (8 passes) — нормаль + tangent friction
    //       с накопленным jn/jt + Coulomb cone clamp.
    //
    // Single-pass position correction приводил к stacking instability:
    // когда A падает на B на полу, pair (A,B) пушит B вниз → пенетрация
    // (B, floor) растёт, но обрабатывается ОДИН раз → B "продавливается"
    // в пол на 1 frame, velocity impulse выталкивает обратно — visible
    // "долбление" lower-body в floor.
    //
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
        GameObject*  goA;
        GameObject*  goB;
        Rigidbody2D* rbA;
        Rigidbody2D* rbB;
        Vec2  rA;    // contact - posA (invariant под translation)
        Vec2  rB;
        Vec2  n;     // normal a→b
        Vec2  t;     // tangent
        float invMA, invMB, invIA, invIB;
        float kn;    // effective mass along normal
        float kt;    // effective mass along tangent
        float mu;    // combined friction coef
        float restitutionBias;
        float jnAcc;
        float jtAcc;
        // Для live position correction: depth_now = pen0 - (ΔB - ΔA)·n,
        // где Δx = posX_now - posX_capture. Convention-agnostic, не зависит
        // от того где narrowphase разместил c.point.
        Vec2  posA0;
        Vec2  posB0;
        float pen0;
    };
    std::vector<ResolveData> resolves;
    resolves.reserve(pairs.size());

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

        const Vec2 posA = goA ? goA->transform.position() : Vec2{ 0, 0 };
        const Vec2 posB = goB ? goB->transform.position() : Vec2{ 0, 0 };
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

        resolves.push_back({
            goA, goB, rbA, rbB, rA, rB, c.normal, t,
            invMA, invMB, invIA, invIB,
            kn, kt,
            std::sqrt(muA * muB),
            bias,
            0.0f, 0.0f,
            posA, posB, c.penetration
        });
    }

    // 4b) Position iterations — live penetration = pen0 - (ΔB - ΔA)·n.
    // Convention-agnostic (не зависит от того где narrowphase разместил
    // c.point). Stacking propagation: pair (A,B) пушит B → pair (B,floor)
    // на следующей итерации видит увеличенную пенетрацию через accumulated Δ.
    constexpr int kPositionIterations = 3;
    for (int iter = 0; iter < kPositionIterations; ++iter) {
        for (auto& r : resolves) {
            const Vec2 posA = r.goA ? r.goA->transform.position() : Vec2{ 0, 0 };
            const Vec2 posB = r.goB ? r.goB->transform.position() : Vec2{ 0, 0 };
            const float dAn = (posA.x - r.posA0.x) * r.n.x + (posA.y - r.posA0.y) * r.n.y;
            const float dBn = (posB.x - r.posB0.x) * r.n.x + (posB.y - r.posB0.y) * r.n.y;
            const float depth = r.pen0 - (dBn - dAn);
            if (depth <= kSlop) continue;

            const float invSum = r.invMA + r.invMB;
            const float correctMag = (depth - kSlop) * kPercent / invSum;
            const Vec2 corr{ r.n.x * correctMag, r.n.y * correctMag };
            if (r.rbA) {
                r.goA->transform.SetPosition({ posA.x - corr.x * r.invMA,
                                                posA.y - corr.y * r.invMA });
            }
            if (r.rbB) {
                r.goB->transform.SetPosition({ posB.x + corr.x * r.invMB,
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
            const float vn = rv.x * r.n.x + rv.y * r.n.y;
            float lambdaN = -(vn + r.restitutionBias) / r.kn;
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

    // --- Phase 5: Dispatch events -------------------------------------------
    // Dedupe по PairKey — manifold породил 2 PairContact с одинаковым key,
    // но событие должно выстрелить один раз. Берём first-occurrence как
    // representative contact.
    std::set<PairKey> current;
    std::set<PairKey> dispatched;
    for (auto& p : pairs) {
        current.insert(p.key);
        if (!dispatched.insert(p.key).second) continue;  // уже обработали

        const bool isNew = !m_LastContacts.count(p.key);
        GameObject* goA = p.key.a->gameObject;
        GameObject* goB = p.key.b->gameObject;
        if (p.isTrigger) {
            if (isNew) {
                if (goA) goA->OnTriggerEnter(p.key.b);
                if (goB) goB->OnTriggerEnter(p.key.a);
            } else {
                if (goA) goA->OnTriggerStay(p.key.b);
                if (goB) goB->OnTriggerStay(p.key.a);
            }
        } else if (p.hasResolve) {
            if (isNew) {
                if (goA) goA->OnCollisionEnter(p.key.b, p.contact);
                if (goB) goB->OnCollisionEnter(p.key.a, p.contact);
            } else {
                if (goA) goA->OnCollisionStay(p.key.b);
                if (goB) goB->OnCollisionStay(p.key.a);
            }
        }
        // else: !isTrigger && !hasResolve — collider без RB, silent
    }

    // Exit-события — пары, которые были в прошлом кадре, но не в текущем.
    for (const auto& k : m_LastContacts) {
        if (current.count(k)) continue;
        const bool wasTrigger = k.a->isTrigger || k.b->isTrigger;
        if (k.a->gameObject && k.a->gameObject->IsAlive()) {
            if (wasTrigger) k.a->gameObject->OnTriggerExit  (k.b);
            else            k.a->gameObject->OnCollisionExit(k.b);
        }
        if (k.b->gameObject && k.b->gameObject->IsAlive()) {
            if (wasTrigger) k.b->gameObject->OnTriggerExit  (k.a);
            else            k.b->gameObject->OnCollisionExit(k.a);
        }
    }

    m_LastContacts = std::move(current);
}

} // namespace Fire2D
