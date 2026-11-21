#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/PostProcess/BloomSettings.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace Fire2D::Graphics {

class Material;
class RenderTexture;
class Texture;

// Ореол ярких мест HDR-кадра (Unity URP Bloom): уменьшение в половинном
// разрешении с порогом -> цепочка уменьшений вдвое -> обратная сборка с
// разбросом (scatter). Результат - текстура половинного разрешения, её
// прибавляет вывод кадра (ApplyFinalGrading). RGBA16F; без float-целей
// (DeviceFeature::ColorRenderableFloat) bloom не работает.
// Владеет цепочкой RT (пересоздаётся при смене размера кадра).
class FIRE2D_EXPORT BloomRenderer {
public:
    BloomRenderer();
    ~BloomRenderer();
    BloomRenderer(const BloomRenderer&)            = delete;
    BloomRenderer& operator=(const BloomRenderer&) = delete;

    // source - линейный кадр width x height. null - выключен / не поддержан.
    std::shared_ptr<Texture> Render(const std::shared_ptr<Texture>& source,
                                    uint32_t width, uint32_t height, const BloomSettings& settings);

    void Invalidate();   // отпустить цепочку (смена/потеря устройства)

private:
    std::vector<std::shared_ptr<RenderTexture>> m_Down, m_Up;
    uint32_t m_W = 0, m_H = 0;
    std::shared_ptr<Material> m_Prefilter, m_Downsample, m_Upsample;
};

} // namespace Fire2D::Graphics
