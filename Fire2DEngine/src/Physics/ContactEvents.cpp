// Step Phase 5: dispatch OnTrigger*/OnCollision* Enter/Stay/Exit событий.
// State: m_LastContacts (пары прошлого кадра) для Enter/Exit переходов.

#include "Fire2D/Physics/PhysicsWorld.h"
#include "Fire2D/Scene/GameObject.h"

#include <set>

namespace Fire2D {

void PhysicsWorld::DispatchContactEvents(const std::vector<PairContact>& pairs) {
    // Dedupe по PairKey - manifold породил 2 PairContact с одинаковым key,
    // но событие должно выстрелить один раз. Берём first-occurrence как
    // representative contact.
    std::set<PairKey> current;
    std::set<PairKey> dispatched;
    for (const auto& p : pairs) {
        // Silent-пары (без trigger и без resolve: collider без RB,
        // kinematic/имass-0 RB) НЕ трекаются - иначе на их исчезновении
        // стрелял OnCollisionExit без парного Enter (ref-counting
        // grounded-логики game-кода уходил в минус).
        if (!p.isTrigger && !p.hasResolve) continue;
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
        // else: !isTrigger && !hasResolve - collider без RB, silent
    }

    // Exit-события - пары, которые были в прошлом кадре, но не в текущем.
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
