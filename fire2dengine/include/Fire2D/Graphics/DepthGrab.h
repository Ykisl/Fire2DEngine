#pragma once

#include "Fire2D/Fire2DExport.h"

#include <cstdint>
#include <memory>

namespace Fire2D::RHI { class IRenderTarget; }

namespace Fire2D::Graphics {

class Texture;
class RenderTexture;

// Снимок scene-DEPTH (opaque-прохода) в отдельную sampleable depth-текстуру -
// Unity `_CameraDepthTexture`. Вызывается МЕЖДУ Pass1 (opaque) и Pass2
// (transparent) в Scene::Render, когда у MainCamera depthTextureMode != None.
// Зеркало SceneColorGrab, только копируется DEPTH (BlitDepth), а не color.
//
// Зачем КОПИЯ, а не прямой сэмпл depth-аттачмента scene-RT: во время Pass2
// depth-буфер scene-RT всё ещё активен (z-тест против opaque), а сэмпл
// текстуры, одновременно прикреплённой к активному FBO, - feedback loop (UB).
// Поэтому копируем после opaque (как Unity), и Pass2/post сэмплят копию.
//
// Grab-RT: COLORLESS (PixelFormat::Unknown) + depthAsTexture (Depth24Stencil8).
// Pooled - пересоздаётся только при смене размера. Invalidate() ОБЯЗАН
// вызываться при пересоздании scene-RT (resize). Mirror SceneColorGrab.
class FIRE2D_EXPORT DepthGrab {
public:
    DepthGrab();
    ~DepthGrab();

    DepthGrab(const DepthGrab&)            = delete;
    DepthGrab& operator=(const DepthGrab&) = delete;

    // Блитит depth scene-RT в depth-grab текстуру, РЕБИНДИТ sceneRT (Pass2
    // продолжает в него) и возвращает depth как Texture (валидна до следующего
    // Grab). nullptr при сбое (нет device / depth-blit не поддержан) - caller
    // трактует как "depth нет" → шейдер берёт дефолт "far" (white = 1.0).
    //
    // ТРЕБОВАНИЕ: depth-формат sceneRT обязан совпадать с Depth24Stencil8
    // (т.е. sceneRT создан с hasStencil=true когда depthTextureMode on - см.
    // RenderPipeline), иначе BlitDepth = GL_INVALID_OPERATION (тихий no-op).
    std::shared_ptr<Texture> Grab(RHI::IRenderTarget* sceneRT, uint32_t w, uint32_t h);

    // Сбросить pooled RT (на resize scene-RT).
    void Invalidate();

private:
    std::shared_ptr<RenderTexture> m_GrabRT;
    uint32_t m_W = 0;
    uint32_t m_H = 0;
};

} // namespace Fire2D::Graphics
