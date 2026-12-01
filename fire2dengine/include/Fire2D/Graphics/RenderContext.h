#pragma once

#include "Fire2D/Fire2DExport.h"

namespace Fire2D::RHI { class IRenderDevice; }
namespace Fire2D::UI { class SDFTextBatch; }

namespace Fire2D::Graphics {

class SpriteBatch;
class LineBatch;
class BaseCamera;

// Per-pass draw-surface, который Scene::Render отдаёт каждому Renderer::Render.
// Медиирует ДВА батча (спрайты + мировые линии/шейпы), чтобы:
//  - подряд идущие однотипные draw'ы коалесцировались в минимум draw call'ов;
//  - переключение sprite<->line авто-флашило противоположный батч (painter-order
//    сохраняется - верёвка ЗА спрайтом перекрывается им).
// Не-батчируемые рендереры (Tilemap/Mesh) зовут FlushBatches() (дренит оба),
// затем рисуют свой mesh.
//
// ВАЖНО: Debug::-overlay использует ОТДЕЛЬНЫЙ LineBatch (флашится последним,
// depth off) и в этот контекст НЕ входит. Здесь только мировая геометрия.
//
// Это НЕ глобальный сервис-локатор GraphicsContext (CurrentDevice/MainCamera/
// SceneColorTexture/RenderAlpha) - тот остаётся как был; RenderContext
// снимает с него снапшот (device/camera/renderAlpha) на время одного Render.
class FIRE2D_EXPORT RenderContext {
public:
    RenderContext(SpriteBatch& sprites, LineBatch& sceneLines,
                  RHI::IRenderDevice* device, BaseCamera* camera, float renderAlpha,
                  Fire2D::UI::SDFTextBatch* sdfText = nullptr);

    // Медиированные аксессоры: переключение вида батча авто-флашит другой.
    SpriteBatch& Sprites();
    LineBatch&   Lines();
    // SDF-текст в мире (TextRenderer с SDF-шрифтом). nullptr - батча нет
    // (нет устройства / шейдера); тогда SDF-текст не рисуется.
    Fire2D::UI::SDFTextBatch* Text();

    // Дренировать ОБА аккумулятора (для не-батчируемого рендерера перед его
    // собственным draw'ом - tilemap-чанки / mesh). На пустом батче - no-op.
    void FlushBatches();

    // Открыть/закрыть оба батча вокруг прохода по бакету (сбрасывает медиацию).
    void BeginPass();
    void EndPass();

    RHI::IRenderDevice* device      = nullptr;
    BaseCamera*         camera      = nullptr;
    float               renderAlpha = 0.0f;

private:
    SpriteBatch& m_Sprites;
    LineBatch&   m_Lines;
    Fire2D::UI::SDFTextBatch* m_Text = nullptr;
    bool         m_SpriteActive = false; // в m_Sprites есть незаслитый run
    bool         m_LineActive   = false; // в m_Lines есть незаслитый run
    bool         m_TextActive   = false; // в m_Text есть незаслитый run

    void FlushSprites();
    void FlushLines();
    void FlushText();
};

} // namespace Fire2D::Graphics
