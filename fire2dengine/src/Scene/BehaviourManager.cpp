#include "Fire2D/Scene/BehaviourManager.h"
#include "Fire2D/Scene/GameObject.h"

namespace Fire2D {

void BehaviourManager::Tick(float dt) {
    // Snapshot длины ДО итерации. Register'ы во время Tick попадут в next
    // tick (новые слоты лежат за пределами snapshot_len). Это сохраняет
    // прежний async-attach контракт.
    const std::size_t snapshot_len = m_Active.size();
    for (std::size_t i = 0; i < snapshot_len; ++i) {
        Behaviour* b = m_Active[i];
        if (!b) continue;                       // unregistered mid-tick
        if (!b->gameObject->IsAlive()) continue;  // Destroy() в этом кадре - уже не тикает
        if (!b->m_Started) {
            b->OnStart();
            b->m_Started = true;
        }
        b->OnUpdate(dt);
    }
    Compact();
}

} // namespace Fire2D
