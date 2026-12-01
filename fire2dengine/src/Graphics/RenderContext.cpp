#include "Fire2D/Graphics/RenderContext.h"

#include "Fire2D/Graphics/LineBatch.h"
#include "Fire2D/Graphics/SpriteBatch.h"
#include "Fire2D/UI/SDFTextBatch.h"

namespace Fire2D::Graphics {

RenderContext::RenderContext(SpriteBatch& sprites, LineBatch& sceneLines,
                             RHI::IRenderDevice* dev, BaseCamera* cam, float alpha,
                             Fire2D::UI::SDFTextBatch* sdfText)
    : device(dev), camera(cam), renderAlpha(alpha),
      m_Sprites(sprites), m_Lines(sceneLines), m_Text(sdfText) {}

// End()/Begin() на пустом батче - no-op.
void RenderContext::FlushSprites() {
    if (!m_SpriteActive) return;
    m_Sprites.End();
    m_Sprites.Begin();
    m_SpriteActive = false;
}

void RenderContext::FlushLines() {
    if (!m_LineActive) return;
    m_Lines.End();
    m_Lines.Begin();
    m_LineActive = false;
}

void RenderContext::FlushText() {
    if (!m_TextActive || !m_Text) return;
    m_Text->End();
    m_Text->Begin();
    m_TextActive = false;
}

// Переключение вида батча дренирует остальные - то, что отсортировано раньше,
// ложится раньше (painter-order).
SpriteBatch& RenderContext::Sprites() {
    FlushLines();
    FlushText();
    m_SpriteActive = true;
    return m_Sprites;
}

LineBatch& RenderContext::Lines() {
    FlushSprites();
    FlushText();
    m_LineActive = true;
    return m_Lines;
}

Fire2D::UI::SDFTextBatch* RenderContext::Text() {
    if (!m_Text) return nullptr;
    FlushSprites();
    FlushLines();
    m_TextActive = true;
    return m_Text;
}

void RenderContext::FlushBatches() {
    FlushSprites();
    FlushLines();
    FlushText();
}

void RenderContext::BeginPass() {
    m_Sprites.Begin();
    m_Lines.Begin();
    if (m_Text) m_Text->Begin();
    m_SpriteActive = false;
    m_LineActive   = false;
    m_TextActive   = false;
}

void RenderContext::EndPass() {
    m_Sprites.End();
    m_Lines.End();
    if (m_Text) m_Text->End();
    m_SpriteActive = false;
    m_LineActive   = false;
    m_TextActive   = false;
}

} // namespace Fire2D::Graphics
