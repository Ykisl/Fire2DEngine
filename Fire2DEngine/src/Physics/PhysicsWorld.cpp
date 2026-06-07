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
        if (rb->isKinematic) {
            rb->ClearAccumForce();
            continue;
        }
        Vec2 acc{ rb->AccumForce().x / std::max(rb->mass, 1e-6f),
                   rb->AccumForce().y / std::max(rb->mass, 1e-6f) };
        if (rb->useGravity) {
            acc.x += rb->gravity.x;
            acc.y += rb->gravity.y;
        }
        // semi-implicit Euler.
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

        rb->ClearAccumForce();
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
    struct PairContact { PairKey key; Contact contact; bool isTrigger; bool hasResolve; };
    std::vector<PairContact> pairs;
    m_Grid.ForEachPair([&](Collider* a, Collider* b) {
        auto ia = idx.find(a);
        auto ib = idx.find(b);
        if (ia == idx.end() || ib == idx.end()) return;
        if (!m_Bounds[ia->second].Intersects(m_Bounds[ib->second])) return;
        Contact c;
        if (!detail::TestContact(a, b, c)) return;

        const bool anyTrigger = a->isTrigger || b->isTrigger;
        bool hasResolve = false;
        if (!anyTrigger) {
            auto* rbA = a->gameObject ? a->gameObject->GetComponent<Rigidbody2D>() : nullptr;
            auto* rbB = b->gameObject ? b->gameObject->GetComponent<Rigidbody2D>() : nullptr;
            const float invA = rbA ? rbA->InvMass() : 0.0f;
            const float invB = rbB ? rbB->InvMass() : 0.0f;
            hasResolve = (invA + invB) > 0.0f;
        }
        pairs.push_back({ MakePair(a, b), c, anyTrigger, hasResolve });
    });

    // --- Phase 4: Resolve solid contacts ------------------------------------
    for (auto& p : pairs) {
        if (!p.hasResolve) continue;
        const Contact& c = p.contact;

        auto* goA = c.a ? c.a->gameObject : nullptr;
        auto* goB = c.b ? c.b->gameObject : nullptr;
        auto* rbA = goA ? goA->GetComponent<Rigidbody2D>() : nullptr;
        auto* rbB = goB ? goB->GetComponent<Rigidbody2D>() : nullptr;
        const float invA = rbA ? rbA->InvMass() : 0.0f;
        const float invB = rbB ? rbB->InvMass() : 0.0f;
        const float invSum = invA + invB;
        if (invSum <= 0.0f) continue;

        // 4a) Position correction. Slop предотвращает jitter на edge contacts.
        constexpr float kSlop    = 0.01f;
        constexpr float kPercent = 0.8f;
        const float correctMag = std::max(c.penetration - kSlop, 0.0f) * kPercent / invSum;
        const Vec2  correction{ c.normal.x * correctMag, c.normal.y * correctMag };
        if (rbA) {
            const Vec2 pos = goA->transform.position();
            goA->transform.SetPosition({ pos.x - correction.x * invA,
                                          pos.y - correction.y * invA });
        }
        if (rbB) {
            const Vec2 pos = goB->transform.position();
            goB->transform.SetPosition({ pos.x + correction.x * invB,
                                          pos.y + correction.y * invB });
        }

        // 4b) Velocity impulse по нормали.
        const Vec2 va = rbA ? rbA->velocity : Vec2{ 0, 0 };
        const Vec2 vb = rbB ? rbB->velocity : Vec2{ 0, 0 };
        const Vec2 rv{ vb.x - va.x, vb.y - va.y };
        const float vn = rv.x * c.normal.x + rv.y * c.normal.y;
        if (vn > 0.0f) continue;  // already separating

        // Restitution: если у обоих есть RB — берём min (Unity-style).
        // Если только у одного — это его значение (без min с нулём от static
        // body, иначе ball-vs-wall стал бы perfectly inelastic).
        float e = 0.0f;
        if (rbA && rbB)      e = std::min(rbA->restitution, rbB->restitution);
        else if (rbA)        e = rbA->restitution;
        else if (rbB)        e = rbB->restitution;
        const float j = -(1.0f + e) * vn / invSum;
        const Vec2  impulse{ c.normal.x * j, c.normal.y * j };
        if (rbA) { rbA->velocity.x -= impulse.x * invA;
                   rbA->velocity.y -= impulse.y * invA; }
        if (rbB) { rbB->velocity.x += impulse.x * invB;
                   rbB->velocity.y += impulse.y * invB; }
    }

    // --- Phase 5: Dispatch events -------------------------------------------
    std::set<PairKey> current;
    for (auto& p : pairs) {
        current.insert(p.key);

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
        // else: !isTrigger && !hasResolve — collider без RB, silent (видим только raycast'ам)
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
