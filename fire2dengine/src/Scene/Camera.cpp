#include "Fire2D/Scene/Camera.h"

#include "Fire2D/Scene/CameraManager.h"
#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/Scene/Scene.h"

namespace Fire2D {

Camera* Camera::CreateOrthographic(Scene& scene, float viewSize) {
    auto* cam = scene.Instantiate<GameObject>()->AddComponent<Camera>();
    cam->gameObject->name = "Camera";
    cam->SetOrthographic(viewSize);
    cam->SetPosition(Math::Vec3{ 0.0f, 0.0f, 10.0f });
    cam->MakeMain();
    return cam;
}

Camera* Camera::CreatePerspective(Scene& scene, float fovDegrees, float nearClip, float farClip) {
    auto* cam = scene.Instantiate<GameObject>()->AddComponent<Camera>();
    cam->gameObject->name = "Camera";
    cam->SetPerspective(fovDegrees, nearClip, farClip);
    cam->SetPosition(Math::Vec3{ 0.0f, 0.0f, 10.0f });
    cam->MakeMain();
    return cam;
}

Math::Vec3 Camera::GetPosePosition() const {
    return gameObject ? gameObject->transform.position() : BaseCamera::GetPosePosition();
}

Math::Quat Camera::GetPoseRotation() const {
    return gameObject ? gameObject->transform.rotation() : BaseCamera::GetPoseRotation();
}

void Camera::SetPosePosition(Math::Vec3 world) {
    if (gameObject) gameObject->transform.SetPosition(world);
    else            BaseCamera::SetPosePosition(world);
}

void Camera::SetPoseRotation(Math::Quat world) {
    if (gameObject) gameObject->transform.SetRotation(world);
    else            BaseCamera::SetPoseRotation(world);
}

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
