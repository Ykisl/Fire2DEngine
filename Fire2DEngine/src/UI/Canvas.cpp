#include "Fire2D/UI/Canvas.h"

#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/Sprite.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/UI/Image.h"
#include "Fire2D/UI/RectTransform.h"

#include <cmath>

namespace Fire2D {

using Math::Rect;
using Math::Vec2;
using Math::Vec4;

Canvas::Canvas() = default;

void Canvas::OnInit() {
    m_UiCamera = std::make_unique<Graphics::Camera2D>(1.0f);
    m_Batch    = std::make_unique<Graphics::SpriteBatch>(1024);
}

Rect Canvas::ReferenceRect() const {
    if (m_CanvasSize.x > 0.0f && m_CanvasSize.y > 0.0f) {
        return { 0.0f, 0.0f, m_CanvasSize.x, m_CanvasSize.y };
    }
    // До первого Render — возвращаем reference; так RectTransform-ы, у
    // которых GetRect() вызывается в OnInit, не получат мусор.
    return { 0.0f, 0.0f, referenceResolution.x, referenceResolution.y };
}

void Canvas::OnRender() {
    if (!m_UiCamera || !m_Batch) return;

    auto* prevMain = Graphics::MainCamera();

    // Сторона: берём viewport текущей main-камеры — Application уже
    // выровнял её под размер окна перед фазой Render.
    uint32_t screenW = 1280, screenH = 720;
    if (prevMain) {
        screenW = prevMain->ViewportWidth();
        screenH = prevMain->ViewportHeight();
    }
    if (screenW == 0 || screenH == 0) return;

    // Unity-style CanvasScaler — выбираем scaleFactor (screen-px на canvas-px)
    // в зависимости от режима, дальше canvasW/H = screen / scaleFactor.
    float scale = 1.0f;

    if (uiScaleMode == UiScaleMode::ConstantPixelSize) {
        // 1 canvas px == scaleFactor screen px (user-supplied).
        scale = (scaleFactor > 0.0f) ? scaleFactor : 1.0f;
    } else {
        // ScaleWithScreenSize: используем referenceResolution + matchMode.
        const float sW = (float)screenW / referenceResolution.x;
        const float sH = (float)screenH / referenceResolution.y;

        switch (screenMatchMode) {
            case ScreenMatchMode::Expand:
                // Канвас расширяется (canvas >= reference). min даёт меньший
                // scale → больший canvas. Reference виден целиком, по одной
                // оси появляется лишнее место.
                scale = std::min(sW, sH);
                break;

            case ScreenMatchMode::Shrink:
                // Канвас сжимается (canvas <= reference). max даёт больший
                // scale → меньший canvas. Reference обрезается по одной оси.
                scale = std::max(sW, sH);
                break;

            case ScreenMatchMode::MatchWidthOrHeight:
            default:
                if (matchWidthOrHeight <= 0.0f)      scale = sW;
                else if (matchWidthOrHeight >= 1.0f) scale = sH;
                else {
                    const float t = matchWidthOrHeight;
                    scale = std::exp(std::log(sW) * (1.0f - t) + std::log(sH) * t);
                }
                break;
        }
    }
    if (scale <= 0.0f) scale = 1.0f;

    const float canvasW = (float)screenW / scale;
    const float canvasH = (float)screenH / scale;
    m_CanvasSize = { canvasW, canvasH };

    m_UiCamera->SetViewport(screenW, screenH);
    m_UiCamera->SetViewSize(canvasH);
    m_UiCamera->position = { canvasW * 0.5f, canvasH * 0.5f };
    m_UiCamera->rotation = 0.0f;
    m_UiCamera->zoom     = 1.0f;
    m_UiCamera->MakeMain();

    m_Batch->Begin();
    for (auto* child : GetChildren()) RenderNode(child);
    m_Batch->End();

    Graphics::SetMainCamera(prevMain);
}

void Canvas::RenderNode(GameObject* node) {
    if (!node || !node->IsAlive()) return;

    auto* rt  = node->GetComponent<RectTransform>();
    auto* img = node->GetComponent<Image>();
    if (rt && img && img->enabled) {
        Graphics::Sprite s;
        s.texture  = img->texture ? img->texture : Graphics::Texture::White();
        s.position = rt->position();
        s.size     = rt->size();
        s.origin   = rt->pivot;
        s.rotation = rt->rotation();
        s.color    = img->color;
        s.uvRect   = img->uvRect;
        m_Batch->Draw(s);
    }

    for (auto* child : node->GetChildren()) RenderNode(child);
}

Canvas* FindCanvasInAncestors(const GameObject* obj) {
    if (!obj) return nullptr;
    auto* cur = obj->GetParent();
    while (cur) {
        // Можем привести только если cur — действительно Canvas. dynamic_cast,
        // потому что у нас полиморфная иерархия GameObject (virtual destructor).
        if (auto* c = dynamic_cast<Canvas*>(cur)) return c;
        cur = cur->GetParent();
    }
    return nullptr;
}

} // namespace Fire2D
