#include "Fire2D/Scene/Camera.h"

#include "Fire2D/Scene/CameraManager.h"
#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/Scene/Scene.h"

namespace Fire2D {

void Camera::OnAttach() {
    Component::OnAttach();
    // Регистрируемся только если GameObject активен в иерархии. На inactive -
    // дождёмся SetActive(true) cascade (OnHierarchyActivityChanged). У камеры нет
    // отдельного enabled-флага (v1: участие гейтится активностью объекта).
    if (gameObject && gameObject->IsActiveInHierarchy()) {
        RegisterIntoManager();
    }
}

void Camera::OnHierarchyActivityChanged(bool nowActive) {
    if (nowActive) RegisterIntoManager();
    else           UnregisterFromManager();
}

void Camera::RegisterIntoManager() {
    if (m_CamRegistered) return;
    Scene* sc = gameObject ? gameObject->GetScene() : nullptr;
    if (!sc) return;                 // free-floating GameObject (тест) - ok
    sc->CameraMgr().Register(this);
    m_CamRegistered = true;
}

void Camera::UnregisterFromManager() {
    if (!m_CamRegistered) return;
    Scene* sc = gameObject ? gameObject->GetScene() : nullptr;
    if (sc) sc->CameraMgr().Unregister(this);
    m_CamRegistered = false;
}

} // namespace Fire2D
