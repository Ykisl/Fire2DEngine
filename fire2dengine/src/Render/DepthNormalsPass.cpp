#include "Fire2D/Render/DepthNormalsPass.h"

#include "Fire2D/Graphics/BaseCamera.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/OccluderStencil.h"   // StencilDisabled
#include "Fire2D/Graphics/RenderTexture.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/Math/Frustum.h"
#include "Fire2D/RHI/ClearFlags.h"
#include "Fire2D/RHI/DepthState.h"
#include "Fire2D/RHI/IRenderDevice.h"
#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/Scene/Renderer.h"
#include "Fire2D/Scene/Scene.h"

#include <algorithm>
#include <optional>
#include <vector>

namespace Fire2D::Render {

namespace {

constexpr int kOpaqueCutoff = 2500;

struct Item {
    Renderer* renderer;
    float     distanceSq;
};

} // namespace

DepthNormalsPass::DepthNormalsPass()  = default;
DepthNormalsPass::~DepthNormalsPass() = default;

void DepthNormalsPass::Invalidate() {
    m_Target.reset();
    m_W = m_H = 0;
}

std::shared_ptr<Graphics::Texture> DepthNormalsPass::Normals() const {
    return m_Target ? m_Target->AsTexture() : nullptr;
}

std::shared_ptr<Graphics::Texture> DepthNormalsPass::Depth() const {
    return m_Target ? m_Target->DepthAsTexture() : nullptr;
}

bool DepthNormalsPass::Render(Scene& scene, Graphics::BaseCamera& camera, uint32_t width, uint32_t height) {
    RHI::IRenderDevice* device = Graphics::CurrentDevice();
    if (!device || width == 0 || height == 0) return false;
    if (!m_Target || m_W != width || m_H != height) {
        Graphics::RenderTextureOptions o;
        o.colorFormat    = RHI::PixelFormat::RGBA8;
        o.hasDepth       = true;
        o.depthAsTexture = true;
        o.filter         = RHI::TextureFilter::Nearest;   // выборки - точные тексели
        o.debugName      = "DepthNormals";
        m_Target = Graphics::RenderTexture::Create(width, height, o);
        m_W = width;
        m_H = height;
        if (!m_Target) { m_W = m_H = 0; return false; }
    }

    // Отбор - как у Scene::Render: непрозрачные, видимые камерой.
    const bool          cull    = camera.frustumCulling;
    const Math::Frustum frustum = cull ? camera.ViewFrustum() : Math::Frustum{};
    const Math::Vec3    eye     = camera.Position();
    std::vector<Item>   items;
    scene.RendererMgr().Compact();
    for (Renderer* r : scene.RendererMgr().Active()) {
        if (!r || !r->gameObject || !r->gameObject->IsAlive()) continue;
        if (!r->gameObject->IsActiveInHierarchy()) continue;
        if (!camera.cullingMask.Includes(r->renderLayer)) continue;
        if (r->shadowCastingMode == ShadowCastingMode::ShadowsOnly) continue;
        if (!r->CanRenderDepthNormals() || r->RenderQueue() >= kOpaqueCutoff) continue;
        const std::optional<Math::Bounds> b = r->WorldBounds();
        if (cull && b && !frustum.Intersects(*b)) continue;
        const Math::Vec3 c = b ? b->center : Math::Vec3(r->gameObject->transform.position());
        const Math::Vec3 v = c - eye;
        items.push_back({ r, Math::Dot(v, v) });
    }
    // Ближние первыми - ранний тест глубины отбрасывает закрытое.
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.distanceSq < b.distanceSq; });

    device->BindRenderTarget(m_Target->Handle());
    device->SetStencilState(Graphics::StencilDisabled());
    RHI::DepthState ds;
    ds.testEnabled  = true;
    ds.writeEnabled = true;
    ds.compare      = RHI::CompareOp::LessEqual;
    device->SetDepthState(ds);
    device->SetClearColor({ 0.5f, 0.5f, 1.0f, 1.0f });   // нормаль "к камере"
    device->Clear(RHI::ClearFlag_Color | RHI::ClearFlag_Depth);

    device->SetInvertCulling(camera.IsMirrored());
    const float alpha = Graphics::RenderAlpha();
    for (const Item& it : items) it.renderer->RenderDepthNormals(alpha);
    device->SetInvertCulling(false);
    device->BindRenderTarget(nullptr);
    return true;
}

} // namespace Fire2D::Render
