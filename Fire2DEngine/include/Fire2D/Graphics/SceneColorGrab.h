#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/RHI/TextureTypes.h"   // RHI::PixelFormat

#include <cstdint>
#include <memory>

namespace Fire2D::RHI { class IRenderTarget; }

namespace Fire2D::Graphics {

class Texture;
class RenderTexture;

// Снимок scene-color (opaque-прохода) в отдельную sampleable текстуру - это
// "grab pass" для refraction / `_SceneColor`-шейдеров. Вызывается МЕЖДУ Pass1
// (opaque) и Pass2 (transparent) в Scene::Render, когда на сцене есть материал
// с grabsSceneColor. Grab-RT - color-only (БЕЗ depth/stencil): depth остаётся у
// scene-RT, поэтому Pass2-вода продолжает depth-тест против opaque-геометрии.
//
// Pooled: RT пересоздаётся только при смене размера/формата. Invalidate() ОБЯЗАН
// вызываться при пересоздании scene-RT (resize/смена формата), иначе grab имел
// бы устаревший размер. Mirror паттерна PostFxMask (pooled aux-RT).
class FIRE2D_EXPORT SceneColorGrab {
public:
    SceneColorGrab();
    ~SceneColorGrab();

    SceneColorGrab(const SceneColorGrab&)            = delete;
    SceneColorGrab& operator=(const SceneColorGrab&) = delete;

    // Блитит color scene-RT в grab-RT, РЕБИНДИТ sceneRT (Pass2 продолжает в
    // него) и возвращает grab как Texture (валидна до следующего Grab).
    // nullptr при сбое (нет device / blit не поддержан) - caller трактует как
    // "scene-color нет" → шейдер берёт дефолт "black".
    std::shared_ptr<Texture> Grab(RHI::IRenderTarget* sceneRT,
                                  uint32_t w, uint32_t h, RHI::PixelFormat fmt);

    // Сбросить pooled RT (на resize/смене формата scene-RT).
    void Invalidate();

private:
    std::shared_ptr<RenderTexture> m_GrabRT;
    uint32_t         m_W   = 0;
    uint32_t         m_H   = 0;
    RHI::PixelFormat m_Fmt = RHI::PixelFormat::RGBA8;
};

} // namespace Fire2D::Graphics
