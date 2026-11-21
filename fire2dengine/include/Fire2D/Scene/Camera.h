#pragma once

#include "Component.h"
#include "Fire2D/Graphics/BaseCamera.h"

#include <functional>

namespace Fire2D {

class Scene;

// Компонент камеры - аналог Camera в Unity. Наследует весь API BaseCamera
// (SetOrthographic/SetPerspective, zoom, MakeMain, ScreenToWorld, ...).
//
// Поза камеры - transform её GameObject'а, как в Unity: камеру двигают как
// любой объект (transform, Tween, родитель - например, игрок), а
// cam->SetPosition/SetRotation/LookAt пишут в тот же transform. Ортокамере
// отступ по z не нужен (видит глубину симметрично вокруг себя); фабрики
// ставят камеру на (0, 0, 10) - так перспективная смотрит на плоскость z=0.
//
// Пример (в Scene::OnLoad):
//   auto* cam = Camera::CreateOrthographic(*this, 20.0f);   // 2D, главная камера
//   cam->backgroundColor = { 0.05f, 0.05f, 0.1f, 1.0f };
//
//   auto* cam = Camera::CreatePerspective(*this, 60.0f);     // 3D, главная камера
//   cam->SetPosition({ 0, 5, 10 }).LookAt({ 0, 0, 0 });
//
// Камера следует за игроком - дочерний объект:
//   cam->gameObject->SetParent(player);
//   cam->gameObject->transform.localPosition = { 0, 1, 10 };
//
// Камера на своём GameObject'е (вторая камера, камера внутри объекта):
//   auto* mm = AddComponent<Camera>();
//   mm->SetOrthographic(18.0f);
//   mm->targetTexture = rt;                                  // мини-карта
class FIRE2D_EXPORT Camera : public Component, public Graphics::BaseCamera {
public:
    // Одна на объект: поза камеры - transform объекта (Unity [DisallowMultipleComponent]).
    using DisallowMultipleComponent = Camera;

    Camera() = default;
    explicit Camera(float viewSize) : Graphics::BaseCamera(viewSize) {}

    // Перед отрисовкой этой камеры в кадре (Unity OnPreRender): RenderPipeline
    // зовёт его до прохода target-камеры. Камера, зависящая от другой (зеркало,
    // портал), выставляет здесь позу - главная камера уже на месте этого кадра.
    std::function<void()> onPreRender;
    // После отрисовки этой камеры в её targetTexture (Unity OnPostRender):
    // обработка результата (размытие, пирамида) до того, как его сэмплят.
    std::function<void()> onPostRender;

    // Новый GameObject в сцене + камера + MakeMain, одной строкой.
    // Ортографическая (2D): по высоте видно viewSize мировых единиц.
    static Camera* CreateOrthographic(Scene& scene, float viewSize);
    // Перспективная (3D): fovDegrees - вертикальный угол обзора в градусах,
    // nearClip/farClip - дистанции плоскостей клипа. Стоит в (0, 0, 10) и
    // смотрит вдоль -Z; направить - SetPosition / LookAt.
    static Camera* CreatePerspective(Scene& scene, float fovDegrees,
                                     float nearClip = 0.1f, float farClip = 1000.0f);

    // При уничтожении объекта - освобождаем слот главной камеры. Из реестра
    // CameraManager камеру снимает Scene::UnregisterComponentsFromManagers
    // (как рендереры - явный unregister в PurgeDestroyed, не из dtor'а).
    ~Camera() override {
        if (IsMain()) Graphics::SetMainCamera(nullptr);
    }

    // Регистрация в Scene::CameraMgr (mirror Renderer): на attach (если объект
    // активен) и на hierarchy-activity cascade. Render::RenderPipeline читает
    // CameraMgr().Active() вместо per-frame скана.
    void OnAttach() override;
    void OnHierarchyActivityChanged(bool nowActive) override;

protected:
    // Поза = transform GameObject'а (до attach - собственная поза BaseCamera).
    Math::Vec3 GetPosePosition() const override;
    Math::Quat GetPoseRotation() const override;
    void       SetPosePosition(Math::Vec3 world) override;
    void       SetPoseRotation(Math::Quat world) override;

private:
    void RegisterIntoManager();
    void UnregisterFromManager();
    bool m_CamRegistered = false;
};

} // namespace Fire2D
