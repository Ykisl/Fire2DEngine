#include "Fire2D/Scene/Renderer.h"

#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/Scene/RendererManager.h"
#include "Fire2D/Scene/Scene.h"

namespace Fire2D {

int Renderer::RenderQueue() const {
    // material == sharedMaterial; null → Unity Transparent default (3000).
    return material ? material->RenderQueue() : 3000;
}

bool Renderer::IsActiveAndEnabled() const {
    return m_Enabled && gameObject && gameObject->IsActiveInHierarchy();
}

void Renderer::OnAttach() {
    Component::OnAttach();
    // Регистрируемся только если enabled И GameObject активен в иерархии.
    // На inactive объекте register'ация дождётся SetActive(true) cascade.
    if (m_Enabled && gameObject && gameObject->IsActiveInHierarchy()) {
        RegisterIntoManager();
        OnEnable();
    }
}

void Renderer::SetEnabled(bool v) {
    if (v == m_Enabled) return;
    m_Enabled = v;
    const bool inHierarchy = gameObject && gameObject->IsActiveInHierarchy();
    if (!inHierarchy) return;  // флаг запомнен, register/unregister подождёт SetActive(true)
    if (v) {
        RegisterIntoManager();
        OnEnable();
    } else {
        OnDisable();
        UnregisterFromManager();
    }
}

void Renderer::OnHierarchyActivityChanged(bool nowActive) {
    if (!m_Enabled) return;     // runtime-флаг главный
    if (nowActive) {
        if (!m_Registered) {
            RegisterIntoManager();
            OnEnable();
        }
    } else {
        if (m_Registered) {
            OnDisable();
            UnregisterFromManager();
        }
    }
}

void Renderer::RegisterIntoManager() {
    if (m_Registered) return;
    Scene* sc = gameObject ? gameObject->GetScene() : nullptr;
    if (!sc) return;             // free-floating GameObject (test pattern); OK
    sc->RendererMgr().Register(this);
    m_Registered = true;
}

void Renderer::UnregisterFromManager() {
    if (!m_Registered) return;
    Scene* sc = gameObject ? gameObject->GetScene() : nullptr;
    if (sc) sc->RendererMgr().Unregister(this);
    m_Registered = false;
}

} // namespace Fire2D
