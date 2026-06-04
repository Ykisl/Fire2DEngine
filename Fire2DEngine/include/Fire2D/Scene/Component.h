#pragma once

#include "Fire2D/Fire2DExport.h"

namespace Fire2D {

class GameObject;

// Базовый класс для всех компонентов сцены (SpriteRenderer, LineRenderer, …).
// Добавляй через GameObject::AddComponent<T>(), получай через GetComponent<T>().
class FIRE2D_EXPORT Component {
public:
    virtual ~Component() = default;

    // Указатель на объект-владелец. Задаётся автоматически при AddComponent.
    GameObject* gameObject = nullptr;

    // Вызывается сразу после того, как gameObject установлен.
    // Для Collider: регистрация в PhysicsWorld сцены.
    virtual void OnAttach() {}

protected:
    Component() = default;

private:
    friend class GameObject;
};

} // namespace Fire2D
