#include "Fire2D/Scene/LateBehaviourManager.h"
#include "Fire2D/Scene/GameObject.h"

namespace Fire2D {

void LateBehaviourManager::Tick(float dt) {
    const std::size_t snapshot_len = m_Active.size();
    for (std::size_t i = 0; i < snapshot_len; ++i) {
        Behaviour* b = m_Active[i];
        if (!b) continue;
        if (!b->gameObject->IsAlive()) continue;  // Destroy() в этом кадре - уже не тикает
        b->OnLateUpdate(dt);
    }
    Compact();
}

} // namespace Fire2D
