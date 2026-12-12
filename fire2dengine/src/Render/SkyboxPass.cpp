#include "Fire2D/Render/SkyboxPass.h"
#include "Fire2D/Scene/RenderSettings.h"
#include "Fire2D/Graphics/BaseCamera.h"
#include "Fire2D/Graphics/Blit.h"
#include "Fire2D/Graphics/BuiltinShaders.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/Mesh.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/RHI/IRenderDevice.h"
#include <algorithm>
#include <cmath>

namespace Fire2D::Render {

void SkyboxPass::Render(const RenderSettings& settings, const Graphics::BaseCamera& camera, bool hdr) {
    using namespace Graphics;
    auto* device = CurrentDevice();
    const auto& texture = settings.skybox.texture;
    if (!device || !texture || !texture->Handle()) return;
    if (!m_Material) {
        auto shader = BuiltinShaders::LoadByUri("builtin://Shaders/Skybox");
        if (!shader) return;
        m_Material = std::make_shared<Material>(shader);
    }
    if (!m_Quad) m_Quad = FullscreenQuad();
    if (!m_Quad) return;

    // Orthographic zoom and camera position must never move the horizon.
    const float extent = camera.projectionType == BaseCamera::ProjectionType::Perspective
        ? std::tan(0.5f * camera.fov) : 0.57735027f;
    const auto x = camera.Right() * (extent * camera.Aspect());
    const auto y = camera.Up() * extent;
    const auto z = camera.Forward();
    auto& mat = *m_Material;
    mat.SetVec4("_RayX", {x.x, x.y, x.z, 0});
    mat.SetVec4("_RayY", {y.x, y.y, y.z, 0});
    mat.SetVec4("_RayZ", {z.x, z.y, z.z, settings.skyboxRotation / 360.f});
    mat.SetColor("_Tint", settings.skyboxTint);
    const bool radiance = texture->Format() == RHI::PixelFormat::RGBA16F ||
                          texture->Format() == RHI::PixelFormat::BC6H;
    mat.SetVec4("_OutputParams", {std::exp2(std::clamp(settings.skyboxExposure,-12.f,12.f)),
        device->IsYFlipped() ? 1.f : -1.f, radiance && !hdr ? 1.f : 0.f,
        radiance && !hdr && !ColorPipeline::LinearEnabled() ? 1.f : 0.f});
    mat.SetTexture("_MainTex", texture, 0);
    m_Quad->Draw(mat);
    mat.SetTexture("_MainTex", {}, 0);
}

} // namespace Fire2D::Render
