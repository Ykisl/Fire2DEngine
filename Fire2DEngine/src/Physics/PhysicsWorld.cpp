// PhysicsWorld - lifecycle (Register/Unregister/broadphase) + Step-оркестрация.
//
// Фазы Step'а разнесены по файлам:
//   Integrator.cpp    - Phase 1: integrate forces (+CCD ветка)
//   Ccd.cpp           - IntegrateCCD + SweepCCD (TOI sweep)
//   ContactSolver.cpp - Phase 4: Sequential Impulses resolve
//   ContactEvents.cpp - Phase 5: OnTrigger*/OnCollision* dispatch
// Queries (Raycast/Overlap) - Queries.cpp; Sweep* - Sweep.cpp;
// narrowphase primitives - Narrowphase*.cpp; Physics:: - PhysicsGlobals.cpp.

#include "Fire2D/Physics/PhysicsWorld.h"

#include "Fire2D/Physics/BoxCollider.h"
#include "Fire2D/Physics/CapsuleCollider.h"
#include "Fire2D/Physics/CircleCollider.h"
#include "Fire2D/Physics/Collider.h"
#include "Fire2D/Physics/ICompositeCollider.h"
#include "Fire2D/Physics/PolygonCollider.h"
#include "Fire2D/Physics/Rigidbody2D.h"
#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/Scene/Scene.h"
#include "Physics/CollisionInternal.h"

#include <algorithm>
#include <unordered_map>

namespace Fire2D {
using namespace Math;

// ===========================================================================
// Collider attach / detach - регистрация в PhysicsWorld активной сцены
// ===========================================================================

void Collider::OnAttach() {
    // Регистрируемся в PhysicsWorld только если GameObject активен в иерархии.
    // На inactive GameObject коллайдер физически отсутствует в физ-мире
    // (query'и его не видят) - регистрация дождётся SetActive(true) cascade.
    if (gameObject && gameObject->GetScene() && gameObject->IsActiveInHierarchy()) {
        gameObject->GetScene()->GetPhysics().Register(this);
        m_PhysicsRegistered = true;
    }
}

Collider::~Collider() {
    // Идемпотентно: Unregister no-op'ит если не было в списке. Не упадёт ни
    // на inactive GameObject (никогда не регистрировались), ни если уже
    // unregister'нулись через OnHierarchyActivityChanged(false).
    if (gameObject && gameObject->GetScene()) {
        gameObject->GetScene()->GetPhysics().Unregister(this);
    }
    m_PhysicsRegistered = false;
}

void Collider::OnHierarchyActivityChanged(bool nowActive) {
    if (!gameObject || !gameObject->GetScene()) return;
    auto& phys = gameObject->GetScene()->GetPhysics();
    if (nowActive) {
        if (!m_PhysicsRegistered) {
            phys.Register(this);
            m_PhysicsRegistered = true;
        }
    } else {
        if (m_PhysicsRegistered) {
            phys.Unregister(this);
            m_PhysicsRegistered = false;
        }
    }
}

// ===========================================================================
// Регистрация
// ===========================================================================

void PhysicsWorld::Register(Collider* c) {
    if (!c) return;
    if (std::find(m_Colliders.begin(), m_Colliders.end(), c) != m_Colliders.end()) return;
    m_Colliders.push_back(c);
    // Composite (tile grid и т.п.) - в отдельный список для query paths,
    // grid broadphase их пропускает (см. m_CompositeColliders комментарий).
    if (dynamic_cast<ICompositeCollider*>(c)) {
        m_CompositeColliders.push_back(c);
    }
}

void PhysicsWorld::Unregister(Collider* c) {
    m_Colliders.erase(std::remove(m_Colliders.begin(), m_Colliders.end(), c),
                      m_Colliders.end());
    m_CompositeColliders.erase(
        std::remove(m_CompositeColliders.begin(), m_CompositeColliders.end(), c),
        m_CompositeColliders.end());

    // Удалить все пары, в которых участвовал c - иначе OnTriggerExit/
    // OnCollisionExit выстрелит с dangling-указателем.
    for (auto it = m_LastContacts.begin(); it != m_LastContacts.end(); ) {
        if (it->a == c || it->b == c) it = m_LastContacts.erase(it);
        else                           ++it;
    }
    // Warm-start cache тоже чистим - dangling pointer в PairKey запутает next Step.
    for (auto it = m_ContactCache.begin(); it != m_ContactCache.end(); ) {
        if (it->first.a == c || it->first.b == c) it = m_ContactCache.erase(it);
        else                                       ++it;
    }
}

// ===========================================================================
// Broadphase
// ===========================================================================

void PhysicsWorld::SetBroadphaseCellSize(float s) { m_Grid.SetCellSize(s); }

void PhysicsWorld::RebuildGrid() const {
    m_Bounds.clear();
    m_Bounds.reserve(m_Colliders.size());
    for (Collider* c : m_Colliders) m_Bounds.push_back(c->GetBounds());

    m_Grid.Clear();
    for (std::size_t i = 0; i < m_Colliders.size(); ++i) {
        // Composite (tile grid) пропускаем: огромный bounds размазался бы на
        // тысячи cells + исказил бы auto cell size. Query paths добавляют их
        // отдельно через m_CompositeColliders.
        if (std::find(m_CompositeColliders.begin(), m_CompositeColliders.end(),
                      m_Colliders[i]) != m_CompositeColliders.end()) continue;
        m_Grid.Insert(m_Colliders[i], m_Bounds[i]);
    }
}

// ===========================================================================
// Step - integrate forces → broadphase → narrowphase → resolve → events
// ===========================================================================

void PhysicsWorld::Step(float dt) {
    // --- Cleanup мёртвых ----------------------------------------------------
    for (auto it = m_Colliders.begin(); it != m_Colliders.end(); ) {
        if (!(*it)->gameObject || !(*it)->gameObject->IsAlive()) it = m_Colliders.erase(it);
        else                                                       ++it;
    }

    // --- Phase 0: Pre-integrate grid rebuild --------------------------------
    // Нужен для SweepCCD в Phase 1: CCD-тела sweep'ятся ДО Phase 2 narrowphase'а,
    // и без свежего grid'а пришлось бы делать O(N) проход по m_Colliders на
    // каждый sweep iter - для bullets это получалось O(N²). Этот rebuild видит
    // post-last-frame-resolve positions, что корректно для static obstacles
    // (главный CCD use case) и приблизительно корректно для dynamic.
    RebuildGrid();

    // --- Phase 1: Integrate forces для всех Rigidbody2D ---------------------
    IntegrateBodies(dt);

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

    // --- Phase 3: Collect contacts ------------------------------------------
    std::vector<PairContact> pairs = CollectContactPairs();

    // --- Phase 4: Resolve solid contacts (Sequential Impulses) --------------
    ResolveContacts(pairs);

    // --- Phase 5: Dispatch events -------------------------------------------
    DispatchContactEvents(pairs);
}

std::vector<PhysicsWorld::PairContact> PhysicsWorld::CollectContactPairs() {
    std::unordered_map<Collider*, std::size_t> idx;
    idx.reserve(m_Colliders.size() * 2);
    for (std::size_t i = 0; i < m_Colliders.size(); ++i) idx.emplace(m_Colliders[i], i);

    // Один pair может породить до 2 contact-точек (manifold для face-on-face
    // OBB-OBB). Каждая точка - свой PairContact с тем же key/triggerness.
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

    // --- Composite colliders (tile grid): динамические тела против тайлов --
    // Composites не в grid'е - пары собираются по bounds-пересечению с
    // телами, у которых есть Rigidbody2D (static-vs-tilemap резолвить
    // нечего). Контактная геометрия per-tile живёт в composite (dispatch
    // по типу динамического шейпа), convention normal a→b = от тела к тайлу.
    constexpr int kMaxCompositeContacts = 8;
    for (Collider* comp : m_CompositeColliders) {
        if (!comp->gameObject || !comp->gameObject->IsAlive()) continue;
        auto* icc = dynamic_cast<const ICompositeCollider*>(comp);
        if (!icc) continue;
        const Rect compBounds = comp->GetBounds();

        for (Collider* c : m_Colliders) {
            if (!c->gameObject || !c->gameObject->IsAlive()) continue;
            auto* rb = c->gameObject->GetComponent<Rigidbody2D>();
            // Без RB пара имеет смысл только для trigger-композита
            // (зоны из тайлов): события для kinematic-игрока и статиков.
            if (!rb && !comp->isTrigger) continue;
            if (!c->GetBounds().Intersects(compBounds)) continue;

            Contact cs[kMaxCompositeContacts];
            int n = 0;
            if (auto* cc = dynamic_cast<CircleCollider*>(c)) {
                // Circle = вырожденная capsule - путь с полным
                // internal-edge filtering и slope-поддержкой.
                const float r = cc->EffectiveRadius();
                n = icc->ContactsVsCapsule(cc->WorldCenter(), r, r,
                                           cs, kMaxCompositeContacts);
            } else if (auto* cap = dynamic_cast<CapsuleCollider*>(c)) {
                n = icc->ContactsVsCapsule(cap->WorldCenter(),
                                           cap->WorldRadius(),
                                           cap->WorldHalfHeight(),
                                           cs, kMaxCompositeContacts);
            } else if (auto* bc = dynamic_cast<BoxCollider*>(c)) {
                // OBB (с учётом вращения тела) как выпуклый полигон.
                const detail::OBB obb = detail::MakeOBB(bc);
                const Vec2 ex{ obb.axisX.x * obb.halfSize.x,
                               obb.axisX.y * obb.halfSize.x };
                const Vec2 ey{ obb.axisY.x * obb.halfSize.y,
                               obb.axisY.y * obb.halfSize.y };
                const Vec2 verts[4] = {
                    { obb.center.x - ex.x - ey.x, obb.center.y - ex.y - ey.y },
                    { obb.center.x + ex.x - ey.x, obb.center.y + ex.y - ey.y },
                    { obb.center.x + ex.x + ey.x, obb.center.y + ex.y + ey.y },
                    { obb.center.x - ex.x + ey.x, obb.center.y - ex.y + ey.y },
                };
                n = icc->ContactsVsConvex(verts, 4, cs, kMaxCompositeContacts);
            } else if (auto* pc = dynamic_cast<PolygonCollider*>(c)) {
                const auto& wv = pc->WorldVertices();
                if (wv.size() >= 3) {
                    n = icc->ContactsVsConvex(wv.data(),
                                              static_cast<int>(wv.size()),
                                              cs, kMaxCompositeContacts);
                }
            }
            if (n == 0) continue;

            const bool anyTrigger = c->isTrigger || comp->isTrigger;
            const bool hasResolve = !anyTrigger && rb && rb->InvMass() > 0.0f;
            const PairKey k = MakePair(c, comp);
            for (int i = 0; i < n; ++i) {
                cs[i].a = c;
                cs[i].b = comp;
                pairs.push_back({ k, cs[i], anyTrigger, hasResolve });
            }
        }
    }
    return pairs;
}

} // namespace Fire2D
