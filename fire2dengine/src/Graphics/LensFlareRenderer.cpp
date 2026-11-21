#include "Fire2D/Graphics/LensFlareRenderer.h"

#include "Fire2D/Graphics/BaseCamera.h"
#include "Fire2D/Graphics/Blit.h"
#include "Fire2D/Graphics/BuiltinShaders.h"
#include "Fire2D/Graphics/ColorPipeline.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/LensFlareData.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/Mesh.h"
#include "Fire2D/Graphics/RenderTexture.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/Math/Mat4.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/RHI/IRenderDevice.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace Fire2D::Graphics {

namespace {

struct Projected {
    Math::Vec3 ndc;     // x, y - NDC; z - глубина окна [0, 1]
    bool       ok = false;
};

Projected Project(const Math::Mat4& vp, Math::Vec3 p, bool zeroToOne) {
    const Math::Vec4 c = vp * Math::Vec4{ p.x, p.y, p.z, 1.0f };
    Projected r;
    if (c.w <= 1e-4f) return r;
    const float z = c.z / c.w;
    r.ndc = { c.x / c.w, c.y / c.w, zeroToOne ? z : z * 0.5f + 0.5f };
    r.ok  = true;
    return r;
}

} // namespace

LensFlareRenderer::LensFlareRenderer()  = default;
LensFlareRenderer::~LensFlareRenderer() = default;

void LensFlareRenderer::Invalidate() {
    m_Target.reset();
}

std::shared_ptr<Texture> LensFlareRenderer::Render(const std::shared_ptr<Texture>& frame, uint32_t width,
                                                   uint32_t height, const BaseCamera& camera,
                                                   std::span<const LensFlareInstance> flares) {
    RHI::IRenderDevice* device = CurrentDevice();
    if (!device || !frame || flares.empty() || width == 0 || height == 0) return nullptr;
    const bool zeroToOne = device->ClipSpaceDepthZeroToOne();
    const Math::Mat4 vp  = camera.ViewProjection();
    const Math::Vec3 camPos = camera.Position();
    const Math::Vec3 camUp  = camera.Up();
    const float screenAspect = float(height) / float(width);   // NDC x на единицу NDC y

    // Что видно: источник перед камерой и около кадра.
    struct Visible { const LensFlareInstance* f; Projected src; float fade; float lightDepth; Math::Vec2 radius; };
    std::vector<Visible> visible;
    for (const LensFlareInstance& f : flares) {
        if (!f.data || f.data->elements.empty() || f.intensity <= 0.0f) continue;
        const Projected src = Project(vp, f.position, zeroToOne);
        if (!src.ok) continue;
        const float edge = std::max(std::abs(src.ndc.x), std::abs(src.ndc.y));
        const float fade = std::clamp((1.15f - edge) / 0.3f, 0.0f, 1.0f);
        if (fade <= 0.0f) continue;
        // Глубина - чуть ближе к камере (корпус лампы не закрывает свой блик).
        const Math::Vec3 toCam = Math::Normalize(camPos - f.position);
        const Projected biased = Project(vp, f.position + toCam * f.occlusionRadius, zeroToOne);
        const Projected up     = Project(vp, f.position + camUp * f.occlusionRadius, zeroToOne);
        const float ry = up.ok ? std::abs(up.ndc.y - src.ndc.y) * 0.5f : 0.01f;   // в UV экрана
        visible.push_back({ &f, src, fade, biased.ok ? biased.ndc.z : src.ndc.z,
                            { ry * screenAspect, ry } });
    }
    if (visible.empty()) return nullptr;

    if (!m_Material) {
        auto shader = BuiltinShaders::LensFlare();
        if (!shader) return nullptr;
        m_Material = std::make_shared<Material>(shader);
        m_Quad     = FullscreenQuad();
    }
    if (!m_Quad) return nullptr;
    if (!m_Target || m_Target->Width() != width || m_Target->Height() != height) {
        RenderTextureOptions o;
        o.colorFormat = device->IsFeatureSupported(RHI::DeviceFeature::ColorRenderableFloat)
                      ? RHI::PixelFormat::RGBA16F : RHI::PixelFormat::RGBA8;
        o.filter      = RHI::TextureFilter::Linear;
        o.debugName   = "LensFlare";
        m_Target = RenderTexture::Create(width, height, o);
        if (!m_Target) return nullptr;
    }

    Blit(frame, *m_Target);                      // кадр как есть, блики - сложением поверх
    device->BindRenderTarget(m_Target->Handle());
    const auto& depth = CameraDepthTexture();
    m_Material->SetTexture("_CameraDepthTexture", depth ? depth : Texture::White(), 0);

    for (const Visible& v : visible) {
        const LensFlareInstance& f = *v.f;
        const Color tint = ColorPipeline::ToRender(f.tint);
        m_Material->SetVec4("_FlareSource", { v.src.ndc.x * 0.5f + 0.5f, v.src.ndc.y * 0.5f + 0.5f, v.lightDepth,
                                              f.occlusion && depth ? 1.0f : 0.0f });
        m_Material->SetVec4("_FlareOcclusion", { v.radius.x, v.radius.y, 0.0f, 0.0f });
        const float axisAngle = std::atan2(v.src.ndc.y, v.src.ndc.x / screenAspect);
        for (const LensFlareElement& e : f.data->elements) {
            const Math::Vec2 center{ v.src.ndc.x * (1.0f - e.position), v.src.ndc.y * (1.0f - e.position) };
            const float angle = e.rotation * 0.017453293f + (e.alignToAxis ? axisAngle : 0.0f);
            const Color c = e.color.ToRender();
            const float k = f.intensity * v.fade;
            m_Material->SetVec4("_FlareXform", { center.x, center.y, std::cos(angle), std::sin(angle) });
            m_Material->SetVec4("_FlareSize", { e.size * 2.0f * f.scale, std::max(e.aspect, 0.01f), screenAspect, 0.0f });
            m_Material->SetVec4("_FlareColor", { c.r * tint.r * k, c.g * tint.g * k, c.b * tint.b * k, 0.0f });
            m_Material->SetVec4("_FlareShape", { float(e.shape), float(std::max(e.sides, 3)),
                                                 std::clamp(e.softness, 0.0f, 1.0f), std::clamp(e.ringWidth, 0.01f, 1.0f) });
            m_Material->SetVec4("_FlareExtra", { float(std::max(e.rays, 2)), e.chromatic, 0.0f, 0.0f });
            m_Quad->Draw(*m_Material);
        }
    }
    m_Target->Resolve();
    return m_Target->AsTexture();
}

} // namespace Fire2D::Graphics
