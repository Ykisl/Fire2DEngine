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

    // Unity-parity SetEnabled (вместо публичного поля - исключает footgun
    // "забыл вызвать reload-управление"). При смене значения фаерится
    // OnEnable()/OnDisable() и компонент un/register'ится в менеджеры
    // сцены.
    void SetEnabled(bool v);

    // Unity-parity hooks. По дефолту no-op; gameplay-Behaviour'ы могут
    // переопределять для setup/teardown состояния. Фаерятся:
    //   - OnEnable: на OnAttach (если enabled), на SetEnabled(true)
    //               при переходе false→true.
    //   - OnDisable: на SetEnabled(false) при переходе true→false, и
    //                при Scene::PurgeDestroyed (перед OnDestroy объекта).
    virtual void OnEnable()  {}
    virtual void OnDisable() {}

    // OnAttach - регистрирует в менеджерах если enabled и фаерит OnEnable.
    void OnAttach() override;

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
