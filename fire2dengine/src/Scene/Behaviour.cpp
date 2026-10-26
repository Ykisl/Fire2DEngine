#include "Fire2D/Scene/Behaviour.h"

#include "Fire2D/Scene/BehaviourManager.h"
#include "Fire2D/Scene/FixedBehaviourManager.h"
#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/Scene/LateBehaviourManager.h"
#include "Fire2D/Scene/Scene.h"

namespace Fire2D {

bool Behaviour::IsActiveAndEnabled() const {
    return m_Enabled && gameObject && gameObject->IsActiveInHierarchy();
}

void Behaviour::OnAttach() {
    Component::OnAttach();
    // Register'имся в менеджеры только если оба флага true: enabled-флаг
    // компонента + GameObject активен в иерархии. Если GameObject inactive,
    // OnEnable дождётся SetActive(true) cascade.
    if (m_Enabled && gameObject && gameObject->IsActiveInHierarchy()) {
        RegisterIntoManagers();
        OnEnable();
    }
}

void Behaviour::SetEnabled(bool v) {
    if (v == m_Enabled) return;  // idempotent
    m_Enabled = v;
    // Если GameObject inactive - просто запоминаем флаг. Никаких register'ов
    // / OnEnable'ов: эффективный state остался false. SetActive(true) cascade
    // подберёт текущее значение m_Enabled.
    const bool inHierarchy = gameObject && gameObject->IsActiveInHierarchy();
    if (!inHierarchy) return;
    if (v) {
        RegisterIntoManagers();
        OnEnable();
    } else {
        OnDisable();
        UnregisterFromManagers();
    }
}

void Behaviour::OnHierarchyActivityChanged(bool nowActive) {
    // Cascade-реакция на SetActive parent'a или своего объекта. Если runtime-
    // флаг disabled - cascade нас не касается (мы и так пропускаемся).
    if (!m_Enabled) return;
    if (nowActive) {
        // Иерархия включилась. Если не зарегистрированы (т.е. до этого
        // были inactive или disabled) - регистрируем и фаерим OnEnable.
        if (!m_Registered) {
            RegisterIntoManagers();
            OnEnable();
        }
    } else {
        // Иерархия выключилась. Если зарегистрированы - OnDisable + unregister.
        if (m_Registered) {
            OnDisable();
            UnregisterFromManagers();
        }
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
