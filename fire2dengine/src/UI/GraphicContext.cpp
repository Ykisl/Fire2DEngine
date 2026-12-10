#include "Fire2D/UI/GraphicContext.h"

#include "Fire2D/Graphics/SpriteBatch.h"
#include "Fire2D/UI/SDFTextBatch.h"

namespace Fire2D::UI {

GraphicContext::GraphicContext(Graphics::SpriteBatch* sprites, SDFTextBatch* sdfText, float ppu,
                               float referencePpu)
    : pixelsPerUnit(ppu), referencePixelsPerUnit(referencePpu), m_Sprites(sprites), m_Text(sdfText) {}

// End()/Begin() на пустом батче - no-op.
void GraphicContext::FlushSprites() {
    if (!m_SpriteActive || !m_Sprites) return;
    m_Sprites->End();
    m_Sprites->Begin();
    m_SpriteActive = false;
}

void GraphicContext::FlushText() {
    if (!m_TextActive || !m_Text) return;
    m_Text->End();
    m_Text->Begin();
    m_TextActive = false;
}

// Переключение вида батча дренирует другой - то, что раньше в обходе дерева,
// ложится раньше (painter-order).
Graphics::SpriteBatch* GraphicContext::Sprites() {
    if (!m_Sprites) return nullptr;
    FlushText();
    m_SpriteActive = true;
    return m_Sprites;
}

SDFTextBatch* GraphicContext::Text() {
    if (!m_Text) return nullptr;
    FlushSprites();
    m_TextActive = true;
    return m_Text;
}

void GraphicContext::BeginPass() {
    if (m_Sprites) m_Sprites->Begin();
    if (m_Text) m_Text->Begin();
    m_SpriteActive = false;
    m_TextActive   = false;
}

void GraphicContext::EndPass() {
    // Порядок не важен: после медиации незаслитый run есть максимум у одного батча.
    if (m_Sprites) m_Sprites->End();
    if (m_Text) m_Text->End();
    m_SpriteActive = false;
    m_TextActive   = false;
}

} // namespace Fire2D::UI
