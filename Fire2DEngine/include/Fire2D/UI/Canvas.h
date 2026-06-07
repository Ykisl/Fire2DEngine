#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Camera2D.h"
#include "Fire2D/Graphics/SpriteBatch.h"
#include "Fire2D/Math/Rect.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/UI/SDFTextBatch.h"

#include <memory>

namespace Fire2D {

// Способ масштабирования UI под текущее разрешение экрана.
//   ConstantPixelSize — 1 reference px = 1 screen px (плюс scaleFactor).
//   ScaleWithScreenSize — UI масштабируется относительно referenceResolution.
enum class UiScaleMode {
    ConstantPixelSize,
    ScaleWithScreenSize,
};

// Под-режим для ScaleWithScreenSize: как именно вписывать reference в экран.
//   MatchWidthOrHeight — slider [0..1] выбирает, к чему привязываться (log-blend).
//   Expand             — канвас расширяется, чтобы reference умещался целиком.
//   Shrink             — канвас сжимается, reference может частично уйти за края.
enum class ScreenMatchMode {
    MatchWidthOrHeight,
    Expand,
    Shrink,
};

// Корневой UI-узел. Сам по себе GameObject — добавляешь его в сцену через
// Instantiate<Canvas>(), потом всё UI делаешь его дочерним:
//   obj->SetParent(canvas);
//
// CanvasScaler переводит reference pixels в screen pixels. UI-элементы
// (RectTransform) задают свои якоря/sizeDelta в reference pixels — движок
// сам выравнивает под текущее окно.
//
// Рендерится в фазе OnRender — после SpriteBatch сцены, до Debug-overlay.
// Несколько Canvas'ов в сцене сортируются по sortOrder (выше = поверх).
class FIRE2D_EXPORT Canvas : public GameObject {
public:
    // --- CanvasScaler настройки -------------------------------------------
    UiScaleMode      uiScaleMode      = UiScaleMode::ScaleWithScreenSize;

    // Для ConstantPixelSize: масштаб user-supplied. UI размером N reference
    // pixels будет N*scaleFactor screen pixels (default 1.0 — 1:1).
    float            scaleFactor      = 1.0f;

    // Логическое разрешение для ScaleWithScreenSize.
    Math::Vec2       referenceResolution = { 1920.0f, 1080.0f };

    // Под-режим ScaleWithScreenSize.
    ScreenMatchMode  screenMatchMode  = ScreenMatchMode::MatchWidthOrHeight;

    // Для screenMatchMode == MatchWidthOrHeight:
    //   0 = match width (по ширине; высота адаптируется)
    //   1 = match height (по высоте; ширина адаптируется)
    //   0.5 = log-blend (Unity default — компромисс)
    float            matchWidthOrHeight = 0.5f;

    // При нескольких Canvas — выше sortOrder рисуется поверх.
    int              sortOrder = 0;

    Canvas();

    // Rect в canvas-pixel space, который сейчас покрывает экран.
    // Размер зависит от aspect окна и CanvasScaler-настроек:
    //   match=0 → ширина зафиксирована = refW, высота = refW/aspect
    //   match=1 → высота зафиксирована = refH, ширина = refH*aspect
    //   match=0.5 → log-blend
    // Top-right визуально соответствует (rect.right, rect.top) = (canvasW, canvasH).
    // До первого OnRender (когда m_CanvasSize пуст) возвращает referenceResolution.
    Math::Rect ReferenceRect() const;

    void OnInit()  override;
    void OnRender() override;

private:
    std::unique_ptr<Graphics::Camera2D>    m_UiCamera;
    std::unique_ptr<Graphics::SpriteBatch> m_Batch;     // Images (Sprite shader)
    std::unique_ptr<SDFTextBatch>          m_TextBatch; // SDF Text (с per-vertex weight)
    Math::Vec2                             m_CanvasSize = { 0.0f, 0.0f };

    void RenderNode(GameObject* node, struct GraphicContext& ctx);
};

// Найти Canvas среди предков gameObject (вверх по иерархии). Возвращает
// nullptr если не нашли. Используется RectTransform'ом для fallback'а.
FIRE2D_EXPORT Canvas* FindCanvasInAncestors(const GameObject* obj);

} // namespace Fire2D
