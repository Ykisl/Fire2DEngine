#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Scene/Component.h"
#include "Fire2D/Scene/IEnabled.h"

namespace Fire2D {

// Behaviour : Component, IEnabled - Unity-parity база для компонентов с
// runtime-флагом enabled. Scene использует менеджер-based dispatch:
// зарегистрированные в BehaviourManager / LateBehaviourManager /
// FixedBehaviourManager тикаются каждый кадр; disabled-Behaviour'ы
// **физически отсутствуют** в этих списках - hot loop их не видит вообще.
//
//   OnAttach фаерится один раз сразу после AddComponent. Если на момент
//   Attach компонент enabled - он регистрируется в менеджерах сцены и
//   получает OnEnable().
//
//   OnStart фаерится один раз перед первым OnUpdate (Unity-parity), внутри
//   BehaviourManager::Tick.
//
//   SetEnabled(true)  → Register в менеджеры + OnEnable()
//   SetEnabled(false) → OnDisable() + Unregister из менеджеров
//
// Наследники: Renderer (SpriteRenderer/LineRenderer/ShapeRenderer/
// TilemapRenderer), Graphic (Image/Text). Если делаешь свой gameplay-
// Component с runtime-toggle - наследуй Behaviour. Тогда твой OnUpdate
// автоматически перестанет вызываться при SetEnabled(false) (без
// dynamic_cast гейтинга в hot loop).
//
// Чисто-data Component'ы (PhysicsMaterial2D-like, ColliderShape) могут
// оставаться Component (всегда тикают через GameObject::ForEachComponent
// fallback - см. Scene::Update).
class FIRE2D_EXPORT Behaviour : public Component, public IEnabled {
public:
    bool IsEnabled() const override { return m_Enabled; }

    // Unity-parity isActiveAndEnabled. true только если m_Enabled И
    // gameObject->IsActiveInHierarchy() (фактически "тикаюсь ли я").
    // Это и есть условие при котором Behaviour в менеджере (m_Registered=true).
    bool IsActiveAndEnabled() const;

    // Unity-parity SetEnabled (вместо публичного поля - исключает footgun
    // "забыл вызвать reload-управление"). При смене значения фаерится
    // OnEnable()/OnDisable() и компонент un/register'ится в менеджеры
    // сцены - НО только если gameObject->IsActiveInHierarchy(). Если
    // GameObject отключён, флаг просто запоминается; register произойдёт
    // когда SetActive(true) приведёт к OnHierarchyActivityChanged cascade.
    void SetEnabled(bool v);

    // Применяет сохранённое значение без lifecycle до активации загруженной сцены.
    void SetEnabledDeferred(bool v) override { m_Enabled = v; }

    // Unity-parity hooks. По дефолту no-op; gameplay-Behaviour'ы могут
    // переопределять для setup/teardown состояния. Фаерятся:
    //   - OnEnable: на OnAttach (если enabled И GameObject active),
    //               на SetEnabled(true) (если GameObject active),
    //               на SetActive(true) cascade (если m_Enabled).
    //   - OnDisable: на SetEnabled(false) (если был зарегистрирован), и
    //                на SetActive(false) cascade (если был зарегистрирован), и
    //                при Scene::PurgeDestroyed (перед OnDestroy объекта).
    virtual void OnEnable()  {}
    virtual void OnDisable() {}

    // Активные Behaviour получают события после Application, в том числе
    // между OnEnable и первым OnStart. На паузе GL может быть недоступен.
    virtual void OnApplicationPause(bool /*paused*/) {}
    virtual void OnApplicationFocus(bool /*focused*/) {}
    virtual void OnLowMemory() {}

    // OnAttach - регистрирует в менеджерах если enabled И GameObject active в
    // иерархии, фаерит OnEnable. На inactive объекте: OnAttach всё равно
    // вызывается (компонент создан), но НЕ register'ится и НЕ фаерит OnEnable
    // - подождёт SetActive(true).
    void OnAttach() override;

    // Cascade-реакция: hierarchy-active state изменился. Если m_Enabled=true,
    // register/OnEnable либо OnDisable/unregister в зависимости от nowActive.
    // Если m_Enabled=false - no-op (наш runtime-флаг главный).
    void OnHierarchyActivityChanged(bool nowActive) override;

protected:
    Behaviour() = default;

private:
    friend class Scene; // Scene::PurgeDestroyed unregister'ит руками

    // Регистрация в менеджерах сцены. Идемпотентно (флаг m_Registered).
    void RegisterIntoManagers();
    void UnregisterFromManagers();

    bool m_Enabled    = true;
    bool m_Registered = false;
};

} // namespace Fire2D
