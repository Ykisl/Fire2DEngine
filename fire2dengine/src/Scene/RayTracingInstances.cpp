#include "Fire2D/Scene/RayTracingInstances.h"

#include "Fire2D/Graphics/BaseCamera.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/Mesh.h"
#include "Fire2D/Scene/Light.h"
#include "Fire2D/Scene/MeshRenderer.h"
#include "Fire2D/Scene/Scene.h"

namespace Fire2D {

bool AddRayTracingInstance(Graphics::RayTracingAccelerationStructure& structure, const MeshRenderer& renderer,
                           const Graphics::RayTracingInstanceSettings& settings) {
    if (!renderer.mesh) return false;
    std::vector<std::shared_ptr<Graphics::Material>> materials;
    const uint32_t subMeshes = renderer.mesh->SubMeshCount();
    for (uint32_t i = 0; i < subMeshes; ++i) {
        std::shared_ptr<Graphics::Material> m = i < renderer.materials.size() ? renderer.materials[i] : nullptr;
        materials.push_back(m ? m : renderer.material);
    }
    structure.AddInstance(renderer.mesh, std::move(materials), renderer.LocalToWorldMatrix(), settings);
    return true;
}

uint32_t AddRayTracingInstances(Graphics::RayTracingAccelerationStructure& structure, Scene& scene,
                                uint32_t renderLayerMask) {
    uint32_t added = 0;
    for (Renderer* r : scene.RendererMgr().Active()) {
        auto* mr = dynamic_cast<MeshRenderer*>(r);
        if (!mr || !mr->IsActiveAndEnabled()) continue;
        if (mr->renderLayer < 0 || mr->renderLayer > 31 || !((renderLayerMask >> mr->renderLayer) & 1u)) continue;
        if (AddRayTracingInstance(structure, *mr)) ++added;
    }
    const Graphics::BaseCamera* cam = Graphics::MainCamera();
    const Math::Vec3 viewer = cam ? cam->Position() : Math::Vec3{ 0, 0, 0 };
    structure.SetLights(BuildLightConstants(scene.LightMgr().Active(), scene.renderSettings, viewer,
                                            Graphics::RenderAlpha()));
    return added;
}

} // namespace Fire2D
