#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/BaseCamera.h"
#include "Fire2D/Graphics/SpriteBatch.h"
#include "Fire2D/Math/Rect.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/UI/SDFTextBatch.h"

#include <memory>

namespace Fire2D::UI {

class GraphicContext;

// Способ масштабирования UI под текущее разрешение экрана.
//   ConstantPixelSize - 1 reference px = 1 screen px (плюс scaleFactor).
//   ScaleWithScreenSize - UI масштабируется относительно referenceResolution.
enum class UiScaleMode {
    ConstantPixelSize,
    ScaleWithScreenSize,
};

// Под-режим для ScaleWithScreenSize: как именно вписывать reference в экран.
//   MatchWidthOrHeight - slider [0..1] выбирает, к чему привязываться (log-blend).
//   Expand             - канвас расширяется, чтобы reference умещался целиком.
//   Shrink             - канвас сжимается, reference может частично уйти за края.
enum class ScreenMatchMode {
    MatchWidthOrHeight,
    Expand,
    Shrink,
};

// Корневой UI-узел. Сам по себе GameObject - добавляешь его в сцену через
// Instantiate<Canvas>(), потом всё UI делаешь его дочерним:
//   obj->SetParent(canvas);
//
// CanvasScaler переводит reference pixels в screen pixels. UI-элементы
// (RectTransform) задают свои якоря/sizeDelta в reference pixels - движок
// сам выравнивает под текущее окно.
//
// Рендерится через внутренний CanvasRenderer-компонент в общем sorted-проходе
// Scene::Render: фиксированный overlay-queue 4000 (выше всех transparent
// q=3000) - UI всегда поверх сцены, без необходимости пользователю ставить
// material.renderQueue. Несколько Canvas'ов в сцене - порядок render
// определяется их Instantiate-порядком (Scene::Render обход).
class FIRE2D_EXPORT Canvas : public GameObject {
public:
    // --- CanvasScaler настройки -------------------------------------------
    UiScaleMode      uiScaleMode      = UiScaleMode::ScaleWithScreenSize;

    // Для ConstantPixelSize: масштаб user-supplied. UI размером N reference
    // pixels будет N*scaleFactor screen pixels (default 1.0 - 1:1).
    float            scaleFactor      = 1.0f;
    float            referencePixelsPerUnit = 1.0f;

    // Логическое разрешение для ScaleWithScreenSize.
    Math::Vec2       referenceResolution = { 1920.0f, 1080.0f };

    // Под-режим ScaleWithScreenSize.
    ScreenMatchMode  screenMatchMode  = ScreenMatchMode::MatchWidthOrHeight;

    // Для screenMatchMode == MatchWidthOrHeight:
    //   0 = match width (по ширине; высота адаптируется)
    //   1 = match height (по высоте; ширина адаптируется)
    //   0.5 = log-blend (Unity default - компромисс)
    float            matchWidthOrHeight = 0.5f;

    // При нескольких Canvas - выше sortOrder рисуется поверх. Реализован:
    // CanvasRenderer.sortingOrder = sortOrder, а сам Canvas живёт в
    // overlay-sortingLayer 30000 (выше всех игровых слоёв) - поэтому UI и
    // полноэкранные оверлеи (fade) всегда поверх мира.
    int              sortOrder = 0;

    Canvas();

    // Rect в canvas-pixel space, который сейчас покрывает экран.
    // Размер зависит от aspect окна и CanvasScaler-настроек:
    //   match=0 → ширина зафиксирована = refW, высота = refW/aspect
    //   match=1 → высота зафиксирована = refH, ширина = refH*aspect
    //   match=0.5 → log-blend
    // Top-right визуально соответствует (rect.right, rect.top) = (canvasW, canvasH).
    // До первого рендер-прохода (когда m_CanvasSize пуст) возвращает referenceResolution.
    Math::Rect ReferenceRect() const;

    // Конвертирует пиксели окна (Input::MousePosition, Y-down) в canvas-pixel
    // координаты (Y-up). Использует кешированный m_CanvasSize и viewport
    // последнего рендер-кадра. Возвращает {0,0} если канвас ещё не рендерился.
    Math::Vec2 ScreenToCanvas(Math::Vec2 screen) const;

    // Найти интерактивный GameObject по canvasPoint. Реальные rect'ы имеют
    // приоритет над hitSlop; если расширенные области пересекаются, выигрывает
    // ближайший визуальный rect, затем порядок рендера. nullptr если не попали.
    GameObject* HitTest(Math::Vec2 canvasPoint) const;

    // Используется EventSystem'ом - экранный размер последнего кадра.
    uint32_t ScreenWidth()  const { return m_LastScreenW; }
    uint32_t ScreenHeight() const { return m_LastScreenH; }

    void OnInit() override;

    // Внутренний рендер-проход - вызывается CanvasRenderer-компонентом из
    // sorted-прохода Scene::Render. Не вызывать вручную.
    void RenderCanvas();

private:
    std::unique_ptr<Graphics::BaseCamera>    m_UiCamera;
    std::unique_ptr<Graphics::SpriteBatch> m_Batch;     // Images (Sprite shader)
    std::unique_ptr<SDFTextBatch>          m_TextBatch; // SDF Text (с per-vertex weight)
    Math::Vec2                             m_CanvasSize = { 0.0f, 0.0f };
    uint32_t                               m_LastScreenW = 0;
    uint32_t                               m_LastScreenH = 0;

    void RenderNode(GameObject* node, GraphicContext& ctx);
};

// Найти Canvas среди предков gameObject (вверх по иерархии). Возвращает
// nullptr если не нашли. Используется RectTransform'ом для fallback'а.
FIRE2D_EXPORT Canvas* FindCanvasInAncestors(const GameObject* obj);

} // namespace Fire2D::UI
