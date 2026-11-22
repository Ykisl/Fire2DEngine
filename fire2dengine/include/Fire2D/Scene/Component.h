#pragma once

#include "Fire2D/Core/ObjectLifetime.h"
#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Quat.h"
#include "Fire2D/Math/Vec2.h"

#include <memory>

namespace Fire2D {

class GameObject;

// Базовый класс для всех компонентов сцены (SpriteRenderer, LineRenderer, …).
// Добавляй через GameObject::AddComponent<T>(), получай через GetComponent<T>().
class FIRE2D_EXPORT Component {
public:
    virtual ~Component() { MarkDestroyed(); }

    // Указатель на объект-владелец. Задаётся автоматически при AddComponent.
    GameObject* gameObject = nullptr;

    // Флаг жизни для слабых ссылок (WeakRef, Action, твины): сбрасывается, когда объект
    // компонента уничтожен (Destroy) или удалён сам компонент; держатель флага видит это и
    // после освобождения памяти. Заводится при первом запросе.
    std::shared_ptr<const ObjectLifetime> Lifetime() const;

    // Вызывается сразу после того, как gameObject установлен.
    // Для Collider: регистрация в PhysicsWorld сцены.
    virtual void OnAttach() {}

    // OnStart - вызывается ровно один раз перед первым OnUpdate этого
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
    //
    // Runtime-enabled-флаг (`enabled`) тут НЕТ - это отдельный mix-in
    // IEnabled (см. Fire2D/Scene/IEnabled.h). Behaviour и Renderer его
    // реализуют. Scene гейтит lifecycle через dynamic_cast<IEnabled*>;
    // чистый Component (без IEnabled) тикает всегда.
    virtual void OnFixedUpdate(float dt) { (void)dt; }  // fixed step (физика)
    virtual void OnUpdate(float dt)      { (void)dt; }
    virtual void OnLateUpdate(float dt)  { (void)dt; }

    // Render-time position/rotation override. Default: nothing (return false).
    // Body-like components (Rigidbody2D, KinematicBody2D) переопределяют
    // чтобы вернуть **интерполированную world позицию** на render'е (lerp
    // между snapshot'нутым prev и cur). Если возвращают true - sprite batch
    // использует `out` вместо `transform.position()`.
    //
    // GameObject::RenderPosition(alpha) walks components, возвращает первый
    // override; если никто не override'нул → `transform.position()`.
    // Это позволяет Scene::Render вообще не знать про interpolation -
    // вся механика инкапсулирована в body component.
    virtual bool RenderPositionOverride(float /*alpha*/, Math::Vec2& /*out*/) const { return false; }
    virtual bool RenderRotationOverride(float /*alpha*/, Math::Quat& /*out*/) const { return false; }

    // Cascade callback: фаерится когда GameObject (или любой его предок) меняет
    // hierarchy-active state - GameObject::SetActive или SetParent изменили
    // IsActiveInHierarchy этого объекта. Top-down порядок: сначала компоненты
    // родителя, потом каждого ребёнка.
    //
    // Default no-op. Behaviour/Renderer override: register/unregister в менеджеры
    // + OnEnable/OnDisable. Collider/Rigidbody2D override: register/unregister в
    // PhysicsWorld. Не путать с runtime SetEnabled - это hierarchy-side cascade
    // (Unity GameObject.SetActive semantics, отдельно от Component.enabled).
    //
    // nowActive == gameObject->IsActiveInHierarchy(). Если хочешь читать своё
    // enabled-флаг - cast<IEnabled*>(this) и спроси IsEnabled() (Behaviour/
    // Renderer уже это делают в своих override'ах).
    virtual void OnHierarchyActivityChanged(bool /*nowActive*/) {}

protected:
    Component() = default;

private:
    friend class GameObject;
    friend class Scene;
    // Менеджеры Unity-like dispatch'а пишут m_Started перед первым OnUpdate
    // компонента и читают его как gate для OnFixedUpdate (см. FixedBehaviourManager).
    friend class BehaviourManager;
    friend class FixedBehaviourManager;
    friend class LateBehaviourManager;
    bool m_Started = false;   // выставляется Scene'ом / BehaviourManager'ом перед первым OnUpdate

    void MarkDestroyed() { if (m_Life) m_Life->alive = false; }
    mutable std::shared_ptr<ObjectLifetime> m_Life;   // null - ещё никто не спрашивал
};

} // namespace Fire2D
