#include "Fire2D/Scene/Renderer.h"

#include "Fire2D/Graphics/Material.h"

namespace Fire2D {

int Renderer::RenderQueue() const {
    // material == sharedMaterial; null → Unity Transparent default (3000).
    return material ? material->RenderQueue() : 3000;
}

} // namespace Fire2D
