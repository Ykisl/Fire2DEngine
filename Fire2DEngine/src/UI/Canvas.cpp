#include "Fire2D/UI/Canvas.h"

#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/Shader.h"
#include "Fire2D/Shading/ShaderAsset.h"
#include "Fire2D/UI/Graphic.h"
#include "Fire2D/UI/RectTransform.h"
#include "Fire2D/UI/SDFTextBatch.h"
#include "Fire2D/UI/VertexSDFText.h"

#include <cmath>
#include <cstdint>

namespace Fire2D::Shading {
    extern const std::uint8_t  kShader_SDF_Text[];
    extern const std::size_t   kShader_SDF_Text_Size;
}

namespace Fire2D {

using Math::Rect;
using Math::Vec2;

Canvas::Canvas() = default;

void Canvas::OnInit() {
    m_UiCamera = std::make_unique<Graphics::Camera2D>(1.0f);
    m_Batch    = std::make_unique<Graphics::SpriteBatch>(1024);

    // Отдельный batch для SDF-текста — собственный VertexSDFText (с
    // per-vertex weight для TMP-style bold) + SDF_Text material.
    if (auto asset = Shading::ParseShaderBinary(
            Shading::kShader_SDF_Text, Shading::kShader_SDF_Text_Size))
    {
        if (auto textShader = Graphics::Shader::FromBinary(*asset,
                                                            VertexSDFTextLayout()))
        {
            auto textMat = std::make_shared<Graphics::Material>(textShader);
            m_TextBatch  = std::make_unique<SDFTextBatch>(textMat, 4096);
        }
    }
}

Rect Canvas::ReferenceRect() const {
    if (m_CanvasSize.x > 0.0f && m_CanvasSize.y > 0.0f) {
        return { 0.0f, 0.0f, m_CanvasSize.x, m_CanvasSize.y };
    }
    return { 0.0f, 0.0f, referenceResolution.x, referenceResolution.y };
}

void Canvas::OnRender() {
    if (!m_UiCamera || !m_Batch) return;

    auto* prevMain = Graphics::MainCamera();

    uint32_t screenW = 1280, screenH = 720;
    if (prevMain) {
        screenW = prevMain->ViewportWidth();
        screenH = prevMain->ViewportHeight();
    }
    if (screenW == 0 || screenH == 0) return;

    // CanvasScaler.
    float scale = 1.0f;
    if (uiScaleMode == UiScaleMode::ConstantPixelSize) {
        scale = (scaleFactor > 0.0f) ? scaleFactor : 1.0f;
    } else {
        const float sW = (float)screenW / referenceResolution.x;
        const float sH = (float)screenH / referenceResolution.y;
        switch (screenMatchMode) {
            case ScreenMatchMode::Expand:
                scale = std::min(sW, sH);
                break;
            case ScreenMatchMode::Shrink:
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

    // Канвас знает только про Graphic-абстракцию: каждый Image/Text/...
    // получает GraphicContext с обоими батчами и сам решает, в какой класть.
    // Images flush первыми, SDF-текст — поверх.
    GraphicContext ctx;
    ctx.spriteBatch  = m_Batch.get();
    ctx.sdfTextBatch = m_TextBatch.get();

    m_Batch->Begin();
    if (m_TextBatch) m_TextBatch->Begin();
    for (auto* child : GetChildren()) RenderNode(child, ctx);
    m_Batch->End();
    if (m_TextBatch) m_TextBatch->End();

    Graphics::SetMainCamera(prevMain);
}

void Canvas::RenderNode(GameObject* node, GraphicContext& ctx) {
    if (!node || !node->IsAlive()) return;

    if (auto* rt = node->GetComponent<RectTransform>()) {
        if (auto* g = node->FindComponent<Graphic>()) {
            g->Render(*rt, ctx);
        }
    }
    for (auto* child : node->GetChildren()) RenderNode(child, ctx);
}

Canvas* FindCanvasInAncestors(const GameObject* obj) {
    if (!obj) return nullptr;
    auto* cur = obj->GetParent();
    while (cur) {
        if (auto* c = dynamic_cast<Canvas*>(cur)) return c;
        cur = cur->GetParent();
    }
    return nullptr;
}

} // namespace Fire2D
