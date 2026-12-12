#pragma once
#include "Fire2D/Fire2DExport.h"
#include <memory>

namespace Fire2D {
struct RenderSettings;
namespace Graphics { class BaseCamera; class Mesh; class Material; }
namespace Render {
class FIRE2D_EXPORT SkyboxPass {
public:
    void Render(const RenderSettings& settings, const Graphics::BaseCamera& camera, bool hdr = false);
private:
    std::shared_ptr<Graphics::Mesh> m_Quad;
    std::shared_ptr<Graphics::Material> m_Material;
};
}
}
