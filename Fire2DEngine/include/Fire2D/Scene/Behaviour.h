#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Scene/Component.h"
#include "Fire2D/Scene/IEnabled.h"

namespace Fire2D {

// Behaviour : Component, IEnabled - Unity-parity база для компонентов с
// runtime-флагом `enabled`. Когда enabled == false, Scene пропускает per-frame
// lifecycle этого компонента (OnUpdate / OnLateUpdate / OnFixedUpdate) и его
// RenderPositionOverride / RenderRotationOverride.
//
//   `OnAttach` и `OnStart` от enabled НЕ зависят:
//     - OnAttach фаерится один раз сразу после AddComponent (immutable).
//     - OnStart фаерится один раз перед первым OnUpdate (когда enabled
//       впервые становится true). Это упрощение Unity (там OnEnable + OnStart
//       упорядочены при переходе false->true; v1 у нас нет OnEnable/OnDisable).
//
//   Наследники: Renderer (SpriteRenderer/LineRenderer/ShapeRenderer/
//   TilemapRenderer), Graphic (Image/Text). Если делаешь свой gameplay-
//   Component с runtime-toggle, тоже наследуй Behaviour - тогда твой
//   OnUpdate автоматически перестанет вызываться при `enabled = false`.
//
// Чисто-data Component'ы (PhysicsMaterial2D-like, ColliderShape) могут
// оставаться Component (всегда "enabled"). Behaviour - именно для тех, чья
// per-frame работа должна toggle'иться.
//
// v1 ограничение: нет callbacks OnEnable/OnDisable на переход enabled.
// Если game-code'у нужна реакция - подпишись/check через polling в OnUpdate.
class FIRE2D_EXPORT Behaviour : public Component, public IEnabled {
public:
    // Прямое поле (Unity-parity): пиши `myBehaviour->enabled = false;`.
    // Никаких callbacks - Scene узнает на следующем тике.
    bool enabled = true;

    bool IsEnabled() const override { return enabled; }

protected:
    Behaviour() = default;
};

} // namespace Fire2D
