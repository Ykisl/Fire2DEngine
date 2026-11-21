#include "Fire2D/Graphics/AmbientOcclusionRenderer.h"

#include "Fire2D/Core/Log.h"
#include "Fire2D/Graphics/BaseCamera.h"
#include "Fire2D/Graphics/Blit.h"
#include "Fire2D/Graphics/BuiltinShaders.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/RenderTexture.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/Math/Mat4.h"
#include "Fire2D/RHI/IRenderDevice.h"

#include <algorithm>

namespace Fire2D::Graphics {

namespace {

std::shared_ptr<RenderTexture> MakeTarget(uint32_t w, uint32_t h, RHI::PixelFormat fmt, const char* name) {
    RenderTextureOptions o;
    o.colorFormat = fmt;
    o.filter      = RHI::TextureFilter::Nearest;   // точные тексели: веса по глубине считает шейдер
    o.wrap        = RHI::TextureWrap::ClampToEdge;
    o.debugName   = name;
    return RenderTexture::Create(w, h, o);
}

std::shared_ptr<Material> MakeStage(const char* keyword) {
    auto shader = BuiltinShaders::AmbientOcclusion();
    if (!shader) return nullptr;
    auto m = std::make_shared<Material>(shader);
    if (keyword) m->EnableKeyword(keyword);
    return m;
}

Math::Vec4 TexelSize(uint32_t w, uint32_t h) {
    return { 1.0f / float(w), 1.0f / float(h), float(w), float(h) };
}

// Срезы x шаги по качеству.
void QualitySteps(AmbientOcclusionQuality q, int& slices, int& steps) {
    switch (q) {
        case AmbientOcclusionQuality::Low:    slices = 2; steps = 4; break;
        case AmbientOcclusionQuality::Medium: slices = 3; steps = 6; break;
        case AmbientOcclusionQuality::High:   slices = 4; steps = 8; break;
    }
}

} // namespace

AmbientOcclusionRenderer::AmbientOcclusionRenderer()  = default;
AmbientOcclusionRenderer::~AmbientOcclusionRenderer() = default;

void AmbientOcclusionRenderer::Invalidate() {
    m_Raw.reset();
    m_Blur.reset();
    m_Final.reset();
    m_W = m_H = 0;
}

std::shared_ptr<Texture> AmbientOcclusionRenderer::Render(const std::shared_ptr<Texture>& normals,
                                                          const std::shared_ptr<Texture>& depth,
                                                          uint32_t width, uint32_t height,
                                                          const AmbientOcclusion& s,
                                                          const BaseCamera& camera) {
    RHI::IRenderDevice* device = CurrentDevice();
    if (!device || !normals || !depth || !s.IsActive() || width < 4 || height < 4) return nullptr;
    if (!device->IsFeatureSupported(RHI::DeviceFeature::ColorRenderableFloat)) {
        static bool warned = false;
        if (!warned) {
            warned = true;
            FIRE2D_WARN("Ambient occlusion: the device cannot render to float targets - AO is off");
        }
        return nullptr;
    }

    const uint32_t aoW = s.halfResolution.value ? std::max((width + 1) / 2, 1u) : width;
    const uint32_t aoH = s.halfResolution.value ? std::max((height + 1) / 2, 1u) : height;
    if (!m_Final || m_W != width || m_H != height || m_Half != s.halfResolution.value) {
        Invalidate();
        m_Raw   = MakeTarget(aoW, aoH, RHI::PixelFormat::RGBA16F, "AmbientOcclusionRaw");
        m_Blur  = MakeTarget(aoW, aoH, RHI::PixelFormat::RGBA16F, "AmbientOcclusionBlur");
        m_Final = MakeTarget(width, height, RHI::PixelFormat::RGBA8, "AmbientOcclusion");
        if (!m_Raw || !m_Blur || !m_Final) { Invalidate(); return nullptr; }
        m_W    = width;
        m_H    = height;
        m_Half = s.halfResolution.value;
    }
    if (!m_Gtao)     m_Gtao     = MakeStage(nullptr);
    if (!m_Blurring) m_Blurring = MakeStage("AO_BLUR");
    if (!m_Upsample) m_Upsample = MakeStage("AO_UPSAMPLE");
    if (!m_Gtao || !m_Blurring || !m_Upsample) return nullptr;

    int slices = 3, steps = 6;
    QualitySteps(s.quality.value, slices, steps);
    const Math::Mat4 proj    = camera.Projection();
    const Math::Mat4 invProj = Math::Mat4::Inverse(proj);
    const bool       ortho   = proj.m[15] > 0.5f;
    const Math::Vec4 params  = { s.radius.value, std::max(s.intensity.value, 0.0f),
                                 std::clamp(s.directLightingStrength.value, 0.0f, 1.0f),
                                 std::clamp(s.falloff.value, 0.01f, 1.0f) };
    const Math::Vec4 params2 = { float(slices), float(steps), std::max(s.maxDistance.value, 0.1f),
                                 device->ClipSpaceDepthZeroToOne() ? 1.0f : 0.0f };
    const Math::Vec4 projP   = { proj.m[0], proj.m[5], ortho ? 1.0f : 0.0f,
                                 0.25f * float(std::min(width, height)) };   // радиус - не больше четверти кадра

    for (Material* m : { m_Gtao.get(), m_Blurring.get(), m_Upsample.get() }) {
        m->SetTexture("_NormalsTex", normals, 1);
        m->SetTexture("_DepthTex", depth, 2);
        m->SetVec4("_TexelSize", TexelSize(width, height));
        m->SetVec4("_AOParams", params);
        m->SetVec4("_AOParams2", params2);
        m->SetVec4("_ProjParams", projP);
        m->SetVec4("_InvProj0", { invProj.m[0],  invProj.m[1],  invProj.m[2],  invProj.m[3] });
        m->SetVec4("_InvProj1", { invProj.m[4],  invProj.m[5],  invProj.m[6],  invProj.m[7] });
        m->SetVec4("_InvProj2", { invProj.m[8],  invProj.m[9],  invProj.m[10], invProj.m[11] });
        m->SetVec4("_InvProj3", { invProj.m[12], invProj.m[13], invProj.m[14], invProj.m[15] });
    }

    // GTAO (источник блита - глубина: шейдер читает её как _DepthTex).
    Blit(depth, *m_Raw, *m_Gtao);
    // Размытие по горизонтали и вертикали с учётом глубины.
    m_Blurring->SetVec4("_SourceTexelSize", TexelSize(aoW, aoH));
    m_Blurring->SetVec4("_BlurDir", { 1.0f, 0.0f, 0.0f, 0.0f });
    Blit(*m_Raw, *m_Blur, *m_Blurring);
    m_Blurring->SetVec4("_BlurDir", { 0.0f, 1.0f, 0.0f, 0.0f });
    Blit(*m_Blur, *m_Raw, *m_Blurring);
    // Полное разрешение + степень intensity, доля на прямой свет.
    m_Upsample->SetVec4("_SourceTexelSize", TexelSize(aoW, aoH));
    Blit(*m_Raw, *m_Final, *m_Upsample);
    device->BindRenderTarget(nullptr);
    return m_Final->AsTexture();
}

} // namespace Fire2D::Graphics
