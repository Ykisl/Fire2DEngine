#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/Sprite.h"
#include "Fire2D/Graphics/Vertex2D.h"
#include "Fire2D/RHI/IRenderDevice.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace Fire2D::Graphics {
using namespace Math;

// Батчинг-рендерер спрайтов: собирает подряд идущие Draw() в один
// большой VBO и выдаёт по одному draw call на текстуру.
//
// Использование:
//   SpriteBatch batch(2000);
//   batch.Begin();
//   for (auto& s : sprites) batch.Draw(s);
//   batch.End();
//
// При смене текстуры или переполнении батч автоматически сбрасывается
// и начинается новый.
class FIRE2D_EXPORT SpriteBatch {
public:
    explicit SpriteBatch(uint32_t maxSpritesPerBatch = 2000);
    ~SpriteBatch();

    SpriteBatch(const SpriteBatch&)            = delete;
    SpriteBatch& operator=(const SpriteBatch&) = delete;

    void Begin();
    void End();

    void Draw(const Sprite& sprite);
    void Draw(const std::shared_ptr<Texture>& texture,
              Vec2 position, Vec2 size,
              Fire2D::Color color = Fire2D::Color::White(),
              float rotation = 0.0f);

    // Заменить стандартный sprite-шейдер своим (например, для эффектов).
    // Шейдер должен принимать StandardVertex2DLayout и семплер u_MainTex.
    void SetMaterial(std::shared_ptr<Material> material);

private:
    void EnsureInitialized();
    void Flush();
    // Лениво создаёт built-in Sprite материал с ALPHA_TEST keyword (_Cutoff=0.5)
    // для per-pixel occluder'ов (Sprite::occluderAlphaTest). Identity этого
    // материала становится flush-key'ом → alpha-occluder'ы идут отдельным run'ом.
    Material* EnsureOccluderAlphaMaterial();

    uint32_t m_MaxSprites;
    uint32_t m_Count = 0;
    bool     m_InBatch     = false;
    bool     m_Initialized = false;
    // Cached на EnsureInitialized из device->IsYFlipped(). GL/GLES = true
    // (нужен V-flip для compensation flip-on-upload), Vulkan/D3D/Metal = false.
    bool     m_NeedsVFlip  = false;

    std::shared_ptr<Material>        m_Material;     // batch default (built-in Sprite, либо SetMaterial)
    std::shared_ptr<Material>        m_OccluderAlphaMaterial;  // built-in Sprite + ALPHA_TEST (per-pixel occluder), lazy
    std::unique_ptr<RHI::IBuffer>    m_VB;
    std::unique_ptr<RHI::IBuffer>    m_IB;
    std::vector<Vertex2D>            m_VertCPU;
    bool                             m_RunActive = false;  // открыт ли run (не перегружаем m_CurTexture==null)
    std::shared_ptr<Texture>         m_CurTexture;
    // Эффективный материал текущего run'а (Sprite::material ?: m_Material). Это
    // flush-key наряду с текстурой/occluder: спрайт с другим материалом идёт
    // отдельным run'ом (отдельный draw call). Держим shared_ptr - жив на Flush.
    std::shared_ptr<Material>        m_CurMaterial;
    // Occluder-флаг текущего run'а (post-fx mask). Это flush-key наряду с
    // текстурой: спрайты одной текстуры, но разной occluder-метки идут
    // отдельными run'ами с разным stencil-state. См. Sprite::excludeFromPostFx.
    bool                             m_CurOccluder = false;
};

} // namespace Fire2D::Graphics
