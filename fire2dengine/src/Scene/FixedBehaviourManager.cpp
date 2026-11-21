#include "Fire2D/Scene/FixedBehaviourManager.h"
#include "Fire2D/Scene/GameObject.h"

namespace Fire2D {

void FixedBehaviourManager::Tick(float dt) {
    const std::size_t snapshot_len = m_Active.size();
    for (std::size_t i = 0; i < snapshot_len; ++i) {
        Behaviour* b = m_Active[i];
        if (!b) continue;
        if (!b->gameObject->IsAlive()) continue;  // Destroy() в этом кадре - уже не тикает
        // NB: НЕ-Started Behaviour'ы пропускают OnFixedUpdate. Это сохраняет
        // прежний контракт (Scene.cpp legacy: "if (c.m_Started) c.OnFixedUpdate(dt)").
        if (b->m_Started) b->OnFixedUpdate(dt);
    }
    Compact();
}

} // namespace Fire2D
