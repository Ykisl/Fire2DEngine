#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Scene/ComponentList.h"

namespace Fire2D {

class Light;

// Реестр активных источников света (зеркало CameraManager/RendererManager).
// Light регистрируется на OnAttach / SetEnabled(true) / SetActive-cascade;
// Scene::Render упаковывает Active() в LightConstants перед проходами.
class FIRE2D_EXPORT LightManager : public ComponentList<Light> {
public:
    const std::vector<Light*>& Active() const { return m_Active; }
};

} // namespace Fire2D
