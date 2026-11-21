#include "Fire2D/Graphics/PostProcess/BloomRenderer.h"

#include "Fire2D/Core/Log.h"
#include "Fire2D/Graphics/Blit.h"
#include "Fire2D/Graphics/BuiltinShaders.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/RenderTexture.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/RHI/IRenderDevice.h"

#include <algorithm>

namespace Fire2D::Graphics {

namespace {

std::shared_ptr<RenderTexture> MakeLevel(uint32_t w, uint32_t h) {
    RenderTextureOptions o;
    o.colorFormat = RHI::PixelFormat::RGBA16F;
    o.filter      = RHI::TextureFilter::Linear;
    o.wrap        = RHI::TextureWrap::ClampToEdge;
    o.debugName   = "BloomLevel";
    return RenderTexture::Create(w, h, o);
}

std::shared_ptr<Material> MakeStage(const char* keyword) {
    auto shader = BuiltinShaders::Bloom();
    if (!shader) return nullptr;
    auto m = std::make_shared<Material>(shader);
    if (keyword) m->EnableKeyword(keyword);
    return m;
}

void SetTexel(Material& m, const RenderTexture& src) {
    m.SetVec4("_TexelSize", { 1.0f / float(src.Width()), 1.0f / float(src.Height()),
                              float(src.Width()), float(src.Height()) });
}

} // namespace

BloomRenderer::BloomRenderer()  = default;
BloomRenderer::~BloomRenderer() = default;

void BloomRenderer::Invalidate() {
    m_Down.clear();
    m_Up.clear();
    m_W = m_H = 0;
}

std::shared_ptr<Texture> BloomRenderer::Render(const std::shared_ptr<Texture>& source,
                                               uint32_t width, uint32_t height,
                                               const BloomSettings& s) {
    RHI::IRenderDevice* device = CurrentDevice();
    if (!device || !source || s.intensity <= 0.0f || width < 4 || height < 4) return nullptr;
    if (!device->IsFeatureSupported(RHI::DeviceFeature::ColorRenderableFloat)) {
        static bool warned = false;
        if (!warned) {
            warned = true;
            FIRE2D_WARN("Bloom: the device cannot render to float targets - bloom is off");
        }
        return nullptr;
    }

    // Уровни: половина кадра, затем вдвое меньше - пока сторона >= 8 и не
    // больше maxIterations.
    const uint32_t baseW = std::max(width / 2, 1u), baseH = std::max(height / 2, 1u);
    int levels = 1;
    for (uint32_t w = baseW, h = baseH; levels < std::clamp(s.maxIterations, 1, 16)
                                        && std::min(w, h) / 2 >= 8; w /= 2, h /= 2)
        ++levels;

    if (m_W != width || m_H != height || int(m_Down.size()) != levels) {
        Invalidate();
        uint32_t w = baseW, h = baseH;
        for (int i = 0; i < levels; ++i, w = std::max(w / 2, 1u), h = std::max(h / 2, 1u)) {
            m_Down.push_back(MakeLevel(w, h));
            m_Up.push_back(i + 1 < levels ? MakeLevel(w, h) : nullptr);   // младший - только down
            if (!m_Down.back() || (i + 1 < levels && !m_Up.back())) { Invalidate(); return nullptr; }
        }
        m_W = width;
        m_H = height;
    }
    if (!m_Prefilter)  m_Prefilter  = MakeStage("BLOOM_PREFILTER");
    if (!m_Downsample) m_Downsample = MakeStage(nullptr);
    if (!m_Upsample)   m_Upsample   = MakeStage("BLOOM_UPSAMPLE");
    if (!m_Prefilter || !m_Downsample || !m_Upsample) return nullptr;

    // Уменьшение: порог на первом уровне.
    m_Prefilter->SetVec4("_TexelSize", { 1.0f / float(width), 1.0f / float(height),
                                         float(width), float(height) });
    m_Prefilter->SetVec4("_Threshold", { std::max(s.threshold, 0.0f),
                                         std::clamp(s.thresholdKnee, 0.0f, 1.0f),
                                         std::max(s.clamp, 0.0f), 0.0f });
    Blit(source, *m_Down[0], *m_Prefilter);
    for (int i = 1; i < levels; ++i) {
        SetTexel(*m_Downsample, *m_Down[size_t(i - 1)]);
        Blit(*m_Down[size_t(i - 1)], *m_Down[size_t(i)], *m_Downsample);
    }

    // Обратная сборка: младший уровень тентом поверх крупного.
    m_Upsample->SetFloat("_Scatter", std::clamp(s.scatter, 0.05f, 0.95f));
    std::shared_ptr<RenderTexture> low = m_Down[size_t(levels - 1)];
    for (int i = levels - 2; i >= 0; --i) {
        SetTexel(*m_Upsample, *low);
        m_Upsample->SetTexture("_HighTex", m_Down[size_t(i)]->AsTexture(), 1);
        Blit(low->AsTexture(), *m_Up[size_t(i)], *m_Upsample);
        low = m_Up[size_t(i)];
    }
    device->BindRenderTarget(nullptr);
    return low->AsTexture();
}

} // namespace Fire2D::Graphics
