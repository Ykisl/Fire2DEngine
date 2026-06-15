#pragma once

#include "Component.h"
#include "Fire2D/Graphics/BaseCamera.h"

namespace Fire2D {

// Компонент камеры - аналог Camera в Unity.
// Наследует все поля и методы BaseCamera напрямую:
//   position, rotation, zoom, SetViewSize(), MakeMain(),
//   ScreenToWorld(), WorldToScreen(), VisibleWorldBounds() …
//
// Пример:
//   void OnInit() override {
//       auto* cam = Instantiate<GameObject>()->AddComponent<Camera>(20.0f);
//       cam->MakeMain();
//       cam->position = { 0, 0 };
//   }
//
// Или просто:
//   auto* cam = Instantiate<GameObject>()->AddComponent<Camera>();
//   cam->SetViewSize(20.0f);
//   cam->MakeMain();
class FIRE2D_EXPORT Camera : public Component, public Graphics::BaseCamera {
public:
    Camera() = default;
    explicit Camera(float viewSize) : Graphics::BaseCamera(viewSize) {}

    // При уничтожении объекта - освобождаем слот главной камеры.
    ~Camera() override {
        if (IsMain()) Graphics::SetMainCamera(nullptr);
    }
};

} // namespace Fire2D
