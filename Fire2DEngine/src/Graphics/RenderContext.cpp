#include "Fire2D/Graphics/RenderContext.h"

#include "Fire2D/Graphics/LineBatch.h"
#include "Fire2D/Graphics/SpriteBatch.h"

namespace Fire2D::Graphics {

RenderContext::RenderContext(SpriteBatch& sprites, LineBatch& sceneLines,
                             RHI::IRenderDevice* dev, BaseCamera* cam, float alpha)
    : device(dev), camera(cam), renderAlpha(alpha),
      m_Sprites(sprites), m_Lines(sceneLines) {}

SpriteBatch& RenderContext::Sprites() {
    // Переключаемся на спрайты - дренируем незаслитые линии, чтобы они легли
    // ПЕРЕД этими спрайтами (painter-order). End()/Begin() на пустом = no-op.
    if (m_LineActive) {
        m_Lines.End();
        m_Lines.Begin();
        m_LineActive = false;
    }
    m_SpriteActive = true;
    return m_Sprites;
}

LineBatch& RenderContext::Lines() {
    if (m_SpriteActive) {
        m_Sprites.End();
        m_Sprites.Begin();
        m_SpriteActive = false;
    }
    m_LineActive = true;
    return m_Lines;
}

void RenderContext::FlushBatches() {
    if (m_SpriteActive) {
        m_Sprites.End();
        m_Sprites.Begin();
        m_SpriteActive = false;
    }
    if (m_LineActive) {
        m_Lines.End();
        m_Lines.Begin();
        m_LineActive = false;
    }
}

void RenderContext::BeginPass() {
    m_Sprites.Begin();
    m_Lines.Begin();
    m_SpriteActive = false;
    m_LineActive   = false;
}

void RenderContext::EndPass() {
    m_Sprites.End();
    m_Lines.End();
    m_SpriteActive = false;
    m_LineActive   = false;
}

} // namespace Fire2D::Graphics
