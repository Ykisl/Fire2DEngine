#pragma once

#include "Fire2D/Fire2DExport.h"

#include <cstdint>
#include <memory>

namespace Fire2D::RHI { class IRenderTarget; }

namespace Fire2D::Graphics {

class Texture;
class Material;
class Mesh;
class RenderTexture;

// Производит R8 occluder-mask из stencil-меток scene-RT (см. OccluderStencil).
//
// Помеченные draw'ы (excludeFromPostFx / Material::SetPostFxOccluder) пишут
// occluder-stencil-бит во время scene->RT прохода. ProduceMask резолвит этот
// stencil в R8-текстуру: создаёт color-only RT, чей FBO ДЕЛИТ depth/stencil
// renderbuffer scene-RT, чистит R8 в 0 и рисует fullscreen quad с per-draw
// stencil-TEST (Equal, ref=1) - там где occluder-бит стоит, пишется 1.
//
// Маска - ДЕДИЦИРОВАННЫЙ кэшируемый RT (НЕ из PostProcessStack temp-пула):
// пул переиспользует RT и мог бы отдать мусор покрытия прошлого кадра.
//
// Кэш ключуется по (sceneRT identity, w, h). Любое пересоздание scene-RT
// (resize / смена формата / смена сцены) ОБЯЗАНО вызвать Invalidate() - mask-RT
// держит ЗАИМСТВОВАННЫЙ depth/stencil RB scene-RT (его не владеет), который
// иначе повис бы dangling.
class FIRE2D_EXPORT PostFxMask {
public:
    PostFxMask();
    ~PostFxMask();

    PostFxMask(const PostFxMask&)            = delete;
    PostFxMask& operator=(const PostFxMask&) = delete;

    // Резолв occluder-mask для текущего кадра. sceneRT должен иметь stencil.
    // Возвращает R8-текстуру (валидна до следующего ProduceMask) либо nullptr
    // при сбое (caller трактует как "маски нет" → post применяется везде).
    std::shared_ptr<Texture> ProduceMask(RHI::IRenderTarget* sceneRT,
                                         uint32_t w, uint32_t h);

    // Сбросить кэш mask-RT (освобождает заимствованный depth/stencil RB-handle).
    void Invalidate();

private:
    void EnsureResources();

    std::shared_ptr<RenderTexture> m_MaskRT;
    std::shared_ptr<Material>      m_ResolveMat;
    std::unique_ptr<Mesh>          m_Quad;
    uint32_t            m_MaskW = 0;
    uint32_t            m_MaskH = 0;
    RHI::IRenderTarget* m_SrcRT = nullptr;   // identity-ключ borrowed RB
    bool                m_WarnedFail = false;
};

} // namespace Fire2D::Graphics
