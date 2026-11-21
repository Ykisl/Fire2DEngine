#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/RenderLayerMask.h"
#include "Fire2D/Math/Vec3.h"
#include "Fire2D/Scene/ComponentList.h"

namespace Fire2D {

namespace Graphics { class VolumeStack; }
class Volume;

// Реестр активных объёмов сцены (зеркало LightManager) + смешивание (Unity
// VolumeManager.Update). Volume регистрируется на OnAttach / SetEnabled(true) /
// SetActive-cascade.
class FIRE2D_EXPORT VolumeManager : public ComponentList<Volume> {
public:
    const std::vector<Volume*>& Active() const { return m_Active; }

    // Смешать объёмы для точки position: stack сбрасывается к значениям по
    // умолчанию, затем объёмы слоёв layerMask с профилем - по возрастанию
    // priority (равные - в порядке регистрации), каждый с весом WeightAt(position).
    // RenderPipeline зовёт для экранной камеры; игра может для своей точки
    // (зона под игроком, звук).
    void Evaluate(Graphics::VolumeStack& stack, Math::Vec3 position, RenderLayerMask layerMask);
};

} // namespace Fire2D
