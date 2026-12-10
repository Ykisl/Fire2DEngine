#pragma once

#include "Fire2D/Fire2DExport.h"

namespace Fire2D::Graphics { class SpriteBatch; }

namespace Fire2D::UI {

class SDFTextBatch;

// Контекст рендера, который Canvas передаёт каждому Graphic. Медиирует два
// батча - как Graphics::RenderContext в мире: Graphic берёт нужный через
// Sprites() / Text(), и переключение вида батча авто-флашит другой. Так
// сохраняется painter-порядок обхода дерева: картинка ПОСЛЕ текста его
// перекрывает, текст после картинки - поверх неё. Без медиации картинки
// рисовались одним проходом в конце, и текст, слитый раньше (смена шрифта =
// смена текстуры = флаш SDF-батча), уходил под картинки, стоящие в дереве
// ДО него.
class FIRE2D_EXPORT GraphicContext {
public:
    GraphicContext(Graphics::SpriteBatch* sprites, SDFTextBatch* sdfText, float pixelsPerUnit = 0.0f,
                   float referencePixelsPerUnit = 1.0f);

    // Медиированные аксессоры. nullptr - батча нет (нет устройства / шейдера).
    Graphics::SpriteBatch* Sprites();   // обычные текстуры (Image, растровый текст)
    SDFTextBatch*          Text();      // SDF-текст (per-vertex weight)

    bool HasSprites() const { return m_Sprites != nullptr; }
    bool HasText()    const { return m_Text != nullptr; }

    // Открыть/закрыть оба батча вокруг обхода дерева (Canvas::RenderCanvas).
    void BeginPass();
    void EndPass();

    // Пикселей экрана на единицу канваса (CanvasScaler scale). Пиксельные
    // шрифты по нему встают на пиксельную сетку. 0 - неизвестно.
    float pixelsPerUnit = 0.0f;
    float referencePixelsPerUnit = 1.0f;

private:
    void FlushSprites();
    void FlushText();

    Graphics::SpriteBatch* m_Sprites = nullptr;
    SDFTextBatch*          m_Text    = nullptr;
    bool                   m_SpriteActive = false;   // в m_Sprites есть незаслитый run
    bool                   m_TextActive   = false;   // в m_Text есть незаслитый run
};

} // namespace Fire2D::UI
