#include "Fire2D/Scene/Behaviour.h"

#include "Fire2D/Scene/BehaviourManager.h"
#include "Fire2D/Scene/FixedBehaviourManager.h"
#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/Scene/LateBehaviourManager.h"
#include "Fire2D/Scene/Scene.h"

namespace Fire2D {

void Behaviour::OnAttach() {
    Component::OnAttach();
    if (m_Enabled) {
        RegisterIntoManagers();
        OnEnable();
    }
}

void Behaviour::SetEnabled(bool v) {
    if (v == m_Enabled) return;  // idempotent
    m_Enabled = v;
    if (v) {
        RegisterIntoManagers();
        OnEnable();
    } else {
        OnDisable();
        UnregisterFromManagers();
    }
}

void Behaviour::RegisterIntoManagers() {
    if (m_Registered) return;
    Scene* sc = gameObject ? gameObject->GetScene() : nullptr;
    if (!sc) return;             // free-floating GameObject (test pattern); OK
    sc->BehaviourMgr().Register(this);
    sc->LateBehaviourMgr().Register(this);
    sc->FixedBehaviourMgr().Register(this);
    m_Registered = true;
}

void Behaviour::UnregisterFromManagers() {
    if (!m_Registered) return;
    Scene* sc = gameObject ? gameObject->GetScene() : nullptr;
    if (sc) {
        sc->BehaviourMgr().Unregister(this);
        sc->LateBehaviourMgr().Unregister(this);
        sc->FixedBehaviourMgr().Unregister(this);
    }
    m_Registered = false;
}

} // namespace Fire2D
