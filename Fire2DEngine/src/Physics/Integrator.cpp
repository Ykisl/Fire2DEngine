// Step Phase 1: integrate forces → velocity → position для всех Rigidbody2D.
// Semi-implicit Euler + drag; CCD-тела уходят в IntegrateCCD (Ccd.cpp).

#include "Fire2D/Physics/PhysicsWorld.h"
#include "Fire2D/Physics/Rigidbody2D.h"
#include "Fire2D/Scene/GameObject.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>

namespace Fire2D {
using namespace Math;

void PhysicsWorld::IntegrateBodies(float dt) {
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

    // Snapshot prev = current world ДО integrate'а каждого RB - для render-time
    // interpolation. Body хранит prev приватно, RenderPositionOverride лерпит.
    for (Rigidbody2D* rb : rigidbodies) rb->SnapshotPreStep();

    for (Rigidbody2D* rb : rigidbodies) {
        // Lazy inertia compute - пользователь либо задал явно, либо ждёт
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

        // --- Position integrate: CCD path vs normal teleport ----------------
        if (rb->useCCD) {
            const float speed = std::sqrt(rb->velocity.x*rb->velocity.x +
                                          rb->velocity.y*rb->velocity.y);
            const bool ccdActive = speed >= rb->ccdMinSpeed && speed > 1e-6f;
            if (ccdActive) {
                IntegrateCCD(rb, dt);
                rb->ClearAccumulators();
                continue;
            }
        }

        // Normal path - simple teleport.
        const Vec2 pos = rb->gameObject->transform.position();
        rb->gameObject->transform.SetPosition(Vec2{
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
            const float rot = rb->gameObject->transform.Rotation2D();
            rb->gameObject->transform.SetRotation2D(rot + rb->angularVelocity * dt);
        }

        rb->ClearAccumulators();
    }
}

} // namespace Fire2D
