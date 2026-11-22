#include "Fire2D/Graphics/PostProcess/ColorGradingLutRenderer.h"

#include "Fire2D/Graphics/Blit.h"
#include "Fire2D/Graphics/BuiltinShaders.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/PostProcess/ColorAdjustments.h"
#include "Fire2D/Graphics/PostProcess/ColorGrading.h"
#include "Fire2D/Graphics/PostProcess/Tonemapping.h"
#include "Fire2D/Graphics/RenderTexture.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/Graphics/Volume/VolumeStack.h"
#include "Fire2D/RHI/IRenderDevice.h"

namespace Fire2D::Graphics {

ColorGradingLutRenderer::ColorGradingLutRenderer()  = default;
ColorGradingLutRenderer::~ColorGradingLutRenderer() = default;

void ColorGradingLutRenderer::Invalidate() {
    m_Lut.reset();
    m_Material.reset();
    m_Valid = false;
}

std::shared_ptr<Texture> ColorGradingLutRenderer::Render(const VolumeStack& v) {
    RHI::IRenderDevice* device = CurrentDevice();
    if (!device || !IsColorGradingActive(v)) return nullptr;

    if (!m_Lut) {
        RenderTextureOptions o;
        o.colorFormat = device->IsFeatureSupported(RHI::DeviceFeature::ColorRenderableFloat)
                      ? RHI::PixelFormat::RGBA16F : RHI::PixelFormat::RGBA8_SRGB;
        o.filter      = RHI::TextureFilter::Linear;
        o.wrap        = RHI::TextureWrap::ClampToEdge;
        o.debugName   = "ColorGradingLut";
        m_Lut   = RenderTexture::Create(kSize * kSize, kSize, o);
        m_Valid = false;
        if (!m_Lut) return nullptr;
    }
    if (!m_Material) {
        auto shader = BuiltinShaders::ColorGradingLut();
        if (!shader) return nullptr;
        m_Material = std::make_shared<Material>(shader);
        m_Material->SetFloat("_LutSize", float(kSize));
    }

    const ColorAdjustments& adj = v.Get<ColorAdjustments>();
    const Color filter = adj.colorFilter.value.ToRender();
    const std::array<float, 6> key = {
        filter.r, filter.g, filter.b,
        1.0f + adj.contrast.value / 100.0f,
        1.0f + adj.saturation.value / 100.0f,
        float(int(v.Get<Tonemapping>().mode.value)),
    };
    if (m_Valid && key == m_Key) return m_Lut->AsTexture();

    m_Material->SetVec4("_ColorFilter", { key[0], key[1], key[2], 1.0f });
    m_Material->SetVec4("_GradeParams", { key[3], key[4], key[5], adj.contrast.value != 0.0f ? 1.0f : 0.0f });
    Blit(Texture::White(), *m_Lut, *m_Material);
    m_Key   = key;
    m_Valid = true;
    return m_Lut->AsTexture();
}

} // namespace Fire2D::Graphics
