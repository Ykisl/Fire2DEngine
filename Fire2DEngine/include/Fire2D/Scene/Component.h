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

    // OnStart — вызывается ровно один раз перед первым OnUpdate этого
    // компонента. К этому моменту GameObject::OnStart уже отработал и
    // все компоненты, добавленные в OnInit / OnStart владельца, доступны
    // через GetComponent<T>(). Используй вместо OnAttach когда нужно
    // resolve'ить sibling-компоненты или setup, требующий полностью
    // инициализированного объекта.
    virtual void OnStart() {}

    // Per-frame lifecycle. Аналог MonoBehaviour в Unity. Scene вызывает
    // ВСЕ Components::OnUpdate владельца ДО его GameObject::OnUpdate, и так
    // же с OnLateUpdate / OnFixedUpdate. Это позволяет Component'ам типа
    // ContentSizeFitter делать pre-layout работу до того, как соседний
    // LayoutGroup-GameObject запустит свой Layout в OnLateUpdate.
    virtual void OnFixedUpdate(float dt) { (void)dt; }  // fixed step (физика)
    virtual void OnUpdate(float dt)      { (void)dt; }
    virtual void OnLateUpdate(float dt)  { (void)dt; }

protected:
    Component() = default;

private:
    friend class GameObject;
    friend class Scene;
    bool m_Started = false;   // выставляется Scene'ом перед первым OnUpdate
};

} // namespace Fire2D
