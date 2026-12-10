#pragma once

#include "Fire2D/Fire2DExport.h"

namespace Fire2D {

// Mixin-интерфейс: компонент имеет runtime-флаг `enabled`. Чистый интерфейс
// (pure virtual + protected dtor). Реализуют Behaviour, Renderer, Light и Volume -
// каждый держит своё `enabled` поле, IsEnabled() возвращает его.
//
// Scene::Update / FixedUpdate / LateUpdate и GameObject::RenderPositionOverride
// делают `dynamic_cast<IEnabled*>(&c)`: если cast успешен и IsEnabled() == false,
// компонент пропускается. Component не имеющий IEnabled (Collider, Rigidbody2D,
// и т.д.) трактуется как всегда enabled - cast возвращает nullptr.
//
// Cost: per-component dynamic_cast при гейтинге. Для типичной сцены (десятки
// компонентов) копейки; для тяжёлых сцен можно перейти на кешированный
// IEnabled* alongside Component* (отложено - нет реальной нужды v1).
//
// Дизайн-решение vs Unity: Unity не имеет IEnabled-интерфейса - там Behaviour
// и Renderer/Collider/... независимо несут `enabled`, а Scene-side проверяет
// конкретный тип. C++/Fire2D: один interface даёт единообразный гейт без
// per-base-class спец-кейса в Scene'е. Иерархия наследования (Renderer :
// Component, Behaviour : Component) остаётся Unity-parity.
class FIRE2D_EXPORT IEnabled {
public:
    virtual bool IsEnabled() const = 0;
    virtual void SetEnabledDeferred(bool value) = 0;

protected:
    ~IEnabled() = default;
};

} // namespace Fire2D
