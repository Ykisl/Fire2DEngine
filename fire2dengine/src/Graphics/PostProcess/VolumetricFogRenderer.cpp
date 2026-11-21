#include "Fire2D/Graphics/PostProcess/VolumetricFogRenderer.h"

#include "Fire2D/Core/Log.h"
#include "Fire2D/Core/ProfileScope.h"
#include "Fire2D/Graphics/Blit.h"
#include "Fire2D/Graphics/BuiltinShaders.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/PostProcess/PostProcessContext.h"
#include "Fire2D/Graphics/PostProcess/VolumetricFog.h"
#include "Fire2D/Graphics/Volume/VolumeStack.h"
#include "Fire2D/Graphics/RenderTexture.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/RHI/IRenderDevice.h"

#include <algorithm>

namespace Fire2D::Graphics {

namespace {

void SetTexel(Material& m, const char* name, uint32_t w, uint32_t h) {
    m.SetVec4(name, { 1.0f / float(w), 1.0f / float(h), float(w), float(h) });
}

void SetParams(Material& m, const VolumetricFog& s) {
    m.SetColor("_FogAlbedo", s.albedo.value);
    m.SetVec4("_FogDensity", { std::max(s.density.value, 0.0f), std::max(s.globalDensity.value, 0.0f),
                               s.baseHeight.value, std::max(s.heightFalloff.value, 0.01f) });
    m.SetVec4("_FogNoise", { s.heightNoise.value, std::max(s.noiseScale.value, 0.0f),
                             std::clamp(s.noiseIntensity.value, 0.0f, 1.0f), 0.0f });
    m.SetVec4("_FogWind", { s.wind.value.x, s.wind.value.y, s.wind.value.z, 0.0f });
    m.SetVec4("_FogLight", { std::clamp(s.anisotropy.value, -0.95f, 0.95f), std::max(s.lightIntensity.value, 0.0f),
                             std::max(s.ambientIntensity.value, 0.0f), std::max(s.sceneScatter.value, 0.0f) });
    m.SetVec4("_FogMarch", { std::max(s.maxDistance.value, 1.0f), float(std::clamp(s.steps.value, 4, 256)), 0.0f, 0.0f });
}

} // namespace

VolumetricFogRenderer::VolumetricFogRenderer() { SetName("VolumetricFog"); }
VolumetricFogRenderer::~VolumetricFogRenderer() = default;

void VolumetricFogRenderer::Invalidate() {
    m_March.reset();
    m_Composite.reset();
    m_Glow.Invalidate();
}

bool VolumetricFogRenderer::IsActive(const VolumeStack& volumes) const {
    return m_Enabled && volumes.Get<VolumetricFog>().IsActive();
}

void VolumetricFogRenderer::Render(PostProcessContext& ctx) {
    const VolumetricFog& settings = ctx.volumes().Get<VolumetricFog>();
    RHI::IRenderDevice* device = CurrentDevice();
    if (!m_March) {
        if (auto shader = BuiltinShaders::VolumetricFog()) {
            m_March     = std::make_shared<Material>(shader);
            m_Composite = std::make_shared<Material>(shader);
            m_Composite->EnableKeyword("FOG_COMPOSITE");
        }
    }
    const bool floatTargets = device && device->IsFeatureSupported(RHI::DeviceFeature::ColorRenderableFloat);
    if (!m_March || !floatTargets) {
        static bool warned = false;
        if (!warned) {
            warned = true;
            FIRE2D_WARN("VolumetricFog: no float render targets or shader - the frame is passed through");
        }
        Blit(ctx.source(), ctx.destination());
        return;
    }

    const uint32_t W = ctx.width(), H = ctx.height();
    const float    k = std::clamp(settings.resolutionScale.value, 0.1f, 1.0f);
    const uint32_t fw = std::max(1u, uint32_t(float(W) * k)), fh = std::max(1u, uint32_t(float(H) * k));

    // 1. Марш.
    auto fog = ctx.AcquireTemp(fw, fh, RHI::PixelFormat::RGBA16F);
    if (!fog) {
        Blit(ctx.source(), ctx.destination());
        return;
    }
    {
        FIRE2D_PROFILE_SCOPE("March");
        SetParams(*m_March, settings);
        SetTexel(*m_March, "_FogTexel", fw, fh);
        ctx.Blit(ctx.source(), *fog, *m_March);
    }

    // 2. Ореол ярких мест (неон, окна): свет, рассеянный туманом, - только то,
    // что ярче порога, широким мягким ореолом (цепочка bloom). Тёмное и среднее
    // не размывается: копия всего кадра в низком разрешении мылила бы картинку
    // сквозь туман, особенно на дальнем плане и узком угле камеры.
    std::shared_ptr<Texture> glow;
    if (settings.sceneScatter.value > 0.0f) {
        FIRE2D_PROFILE_SCOPE("Glow");
        BloomSettings b;
        b.intensity     = 1.0f;
        b.threshold     = std::max(settings.sceneScatterThreshold.value, 0.0f);
        b.thresholdKnee = 0.5f;
        b.scatter       = std::clamp(settings.sceneScatterSpread.value, 0.0f, 1.0f);
        b.maxIterations = 8;
        glow = m_Glow.Render(ctx.source(), W, H, b);
    }
    if (!glow) glow = Texture::Black();

    // 3. Сборка в полном разрешении.
    FIRE2D_PROFILE_SCOPE("Composite");
    SetParams(*m_Composite, settings);
    SetTexel(*m_Composite, "_FogTexel", fw, fh);
    m_Composite->SetTexture("_FogTex", fog->AsTexture(), 3);
    m_Composite->SetTexture("_SceneGlow", glow, 4);
    ctx.Blit(ctx.source(), ctx.destination(), *m_Composite);
}

} // namespace Fire2D::Graphics
