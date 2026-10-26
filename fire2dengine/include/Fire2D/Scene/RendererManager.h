#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Scene/ComponentList.h"
#include "Fire2D/Scene/Renderer.h"

namespace Fire2D {

// Менеджер активных рендереров. Scene::Render сам читает Active() для сорта
// + partition'а (нет Tick'а - render не lifecycle-фаза). Compact() вызывается
// в начале Render() чтобы убрать nullptr-слоты от disabled/destroyed
// рендереров до того как они попадут в sort/partition.
class FIRE2D_EXPORT RendererManager : public ComponentList<Renderer> {
public:
    const std::vector<Renderer*>& Active() const { return m_Active; }
};

} // namespace Fire2D
