#include "Fire2D/Graphics/ShadowMap.h"

#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/RenderTexture.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/RHI/ClearFlags.h"
#include "Fire2D/RHI/DepthState.h"
#include "Fire2D/RHI/IRenderDevice.h"

namespace Fire2D::Graphics {

namespace {
std::shared_ptr<RenderTexture> s_Empty;
}

std::shared_ptr<Texture> EmptyShadowMap() {
    RHI::IRenderDevice* device = CurrentDevice();
    if (!device) return nullptr;
    if (!s_Empty) {
        RenderTextureOptions o;
        o.colorFormat    = RHI::PixelFormat::Unknown;   // только глубина
        o.hasDepth       = true;
        o.depthAsTexture = true;
        o.depthCompare   = true;
        o.filter         = RHI::TextureFilter::Linear;
        o.debugName      = "EmptyShadowMap";
        s_Empty = RenderTexture::Create(1, 1, o);
        if (!s_Empty) return nullptr;
        // Глубина 1.0 (дальняя): любая опорная глубина <= 1 - "освещено".
        device->BindRenderTarget(s_Empty->Handle());
        RHI::DepthState ds;
        ds.testEnabled  = true;
        ds.writeEnabled = true;   // маска записи глубины - иначе Clear её не тронет
        device->SetDepthState(ds);
        device->Clear(RHI::ClearFlag_Depth);
        device->BindRenderTarget(nullptr);
    }
    return s_Empty->DepthAsTexture();
}

void EnsureShadowMapBound() {
    if (GlobalTexture(kShadowMapTextureName)) return;
    if (auto empty = EmptyShadowMap()) SetGlobalTexture(kShadowMapTextureName, std::move(empty));
}

void ResetShadowMaps() {
    SetGlobalTexture(kShadowMapTextureName, nullptr);
    s_Empty.reset();
}

} // namespace Fire2D::Graphics
