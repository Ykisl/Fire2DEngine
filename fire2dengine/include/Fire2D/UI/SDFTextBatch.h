#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/Math/Rect.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/RHI/IRenderDevice.h"
#include "Fire2D/UI/VertexSDFText.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace Fire2D::UI {

// Glyph quad для SDFTextBatch.
//
// position/size/origin/uvRect/color - как у Graphics::Sprite.
// weight (per-glyph) - bold-offset SDF threshold.
// italicSkew - горизонтальный shift верхних вершин quad'а в pixel'ах (CPU-side).
struct SDFTextQuad {
    std::shared_ptr<Graphics::Texture> texture;
    Math::Vec2 position   = { 0.0f, 0.0f };
    Math::Vec2 size       = { 1.0f, 1.0f };
    Math::Vec2 origin     = { 0.5f, 0.5f }; // нормализованная точка привязки (0..1)
    Color      color      = Color::White();
    Math::Rect uvRect     = { 0.0f, 0.0f, 1.0f, 1.0f };
    float      weight     = 0.0f;
    float      italicSkew = 0.0f; // top.x += italicSkew (в pixel'ах)
    float      rotation   = 0.0f; // поворот вокруг Z, радианы (мировой TextRenderer)
};

// SDF-text batcher. Аналог SpriteBatch'а, но с per-vertex weight для
// корректного TMP-style bold через сдвиг SDF threshold в шейдере, и
// поддержкой italic через shear top-vertices.
//
// Конструктор требует материал с SDF-Text шейдером (Material::weight
// читается из VertexSDFText::weight). Создаётся обычно Canvas'ом один раз.
class FIRE2D_EXPORT SDFTextBatch {
public:
    explicit SDFTextBatch(std::shared_ptr<Graphics::Material> material,
                          uint32_t maxGlyphsPerBatch = 4096);
    ~SDFTextBatch();

    SDFTextBatch(const SDFTextBatch&)            = delete;
    SDFTextBatch& operator=(const SDFTextBatch&) = delete;

    void Begin();
    void End();
    void Draw(const SDFTextQuad& q);

private:
    void EnsureInitialized();
    void Flush();

    std::shared_ptr<Graphics::Material> m_Material;
    uint32_t                            m_MaxGlyphs;
    uint32_t                            m_Count       = 0;
    bool                                m_InBatch     = false;
    bool                                m_Initialized = false;
    bool                                m_NeedsVFlip  = false; // см. SpriteBatch

    std::unique_ptr<RHI::IBuffer>            m_VB;
    std::unique_ptr<RHI::IBuffer>            m_IB;
    std::vector<VertexSDFText>               m_VertCPU;
    std::shared_ptr<Graphics::Texture>       m_CurTexture;
};

} // namespace Fire2D::UI
