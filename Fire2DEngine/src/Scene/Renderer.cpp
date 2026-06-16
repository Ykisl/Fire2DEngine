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

void Renderer::OnAttach() {
    Component::OnAttach();
    if (m_Enabled) {
        RegisterIntoManager();
        OnEnable();
    }
}

void Renderer::SetEnabled(bool v) {
    if (v == m_Enabled) return;
    m_Enabled = v;
    if (v) {
        RegisterIntoManager();
        OnEnable();
    } else {
        OnDisable();
        UnregisterFromManager();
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
