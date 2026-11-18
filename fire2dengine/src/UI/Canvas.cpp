#include "Fire2D/UI/Canvas.h"

#include "Fire2D/Graphics/BuiltinShaders.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/RenderContext.h"
#include "Fire2D/Graphics/Shader.h"
#include "Fire2D/Scene/Renderer.h"
#include "Fire2D/Graphics/RenderLayerMask.h"
#include "Fire2D/UI/Graphic.h"
#include "Fire2D/UI/PointerHandler.h"
#include "Fire2D/UI/RectTransform.h"
#include "Fire2D/UI/SDFTextBatch.h"
#include "Fire2D/UI/VertexSDFText.h"

#include <cmath>

namespace Fire2D {

using Math::Rect;
using Math::Vec2;

namespace {

// Overlay-сortingLayer для ВСЕХ Canvas'ов. Игровые рендереры сортируются по
// sortingLayer (у слоёв уровня это orderIndex 0..N), поэтому Canvas обязан
// сидеть ВЫШЕ них - иначе трава/вода/спрайты с бо́льшим sortingLayer
// рисуются поверх UI и полноэкранных fade-оверлеев.
constexpr int kUiOverlaySortingLayer = 30000;

// Внутренний Renderer-компонент Canvas'а. Не-батчируемый: дренит scene-батчи
// перед UI-проходом, потом просит Canvas нарисоваться в свои внутренние батчи
// (UI-камера/SpriteBatch/SDFTextBatch).
//
// RenderQueue() переопределён в фиксированный UI overlay queue 4000 (выше
// transparent 3000). ВАЖНО: queue лишь делит проходы opaque/transparent, а
// порядок ВНУТРИ transparent-бакета задают sortingLayer -> sortingOrder ->
// depth, поэтому overlay-ность обеспечивает именно sortingLayer (см. выше).
class CanvasRenderer : public Renderer {
public:
    // UI overlay queue. Unity uses ~5000 для UGUI; Fire2D пока использует
    // только {opaque <2500, transparent ≥2500}, 4000 - чёткий "после всего".
    static constexpr int kUiQueue = 4000;

    Canvas* canvas = nullptr;

    int        RenderQueue() const override { return kUiQueue; }
    std::optional<Math::Bounds> WorldBounds() const override { return std::nullopt; }   // overlay: не отсекается

    void Render(Graphics::RenderContext& ctx) override {
        if (!IsEnabled() || !canvas) return;
        // Overlay-слой + порядок между Canvas'ами (Canvas::sortOrder).
        // Обновляем каждый кадр: sortOrder может поменяться в рантайме.
        sortingLayer = kUiOverlaySortingLayer;
        sortingOrder = canvas->sortOrder;
        // UI меняет MainCamera + рисует своими батчами - дренить мировые
        // батчи (sprites/lines) перед swap'ом камеры.
        ctx.FlushBatches();
        canvas->RenderCanvas();
    }
};

} // namespace

Canvas::Canvas() = default;

void Canvas::OnInit() {
    m_UiCamera = std::make_unique<Graphics::BaseCamera>(1.0f);
    m_Batch    = std::make_unique<Graphics::SpriteBatch>(1024);

    // Отдельный batch для SDF-текста - собственный VertexSDFText (с
    // per-vertex weight для TMP-style bold) + встроенный SDF_Text шейдер.
    // Layout передаём явно (вершина шире стандартного Vertex).
    if (auto textShader = Graphics::BuiltinShaders::SDFText(VertexSDFTextLayout())) {
        auto textMat = std::make_shared<Graphics::Material>(textShader);
        m_TextBatch  = std::make_unique<SDFTextBatch>(textMat, 4096);
    }

    // Регистрируемся в общий sorted-проход Scene::Render через Renderer-
    // компонент (заменяет прежний OnRender override на GameObject).
    auto* r = AddComponent<CanvasRenderer>();
    r->canvas = this;
    // UI садится на рендер-слой "UI" (Unity-parity), чтобы target-камеры
    // (минимап/зеркало) могли исключить его через cullingMask и не рисовать UI
    // (в т.ч. свой же дисплей RT) в свой проход. Дефолтная маска включает UI ->
    // на экране всё как прежде; отличается только у камеры, снявшей бит UI.
    r->renderLayer = RenderLayerMask::kUI;
    // Overlay поверх ВСЕХ игровых sortingLayer (0..N) + порядок между Canvas'ами.
    r->sortingLayer = kUiOverlaySortingLayer;
    r->sortingOrder = sortOrder;
}

Rect Canvas::ReferenceRect() const {
    if (m_CanvasSize.x > 0.0f && m_CanvasSize.y > 0.0f) {
        return { 0.0f, 0.0f, m_CanvasSize.x, m_CanvasSize.y };
    }
    return { 0.0f, 0.0f, referenceResolution.x, referenceResolution.y };
}

void Canvas::RenderCanvas() {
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
    m_CanvasSize  = { canvasW, canvasH };
    m_LastScreenW = screenW;
    m_LastScreenH = screenH;

    m_UiCamera->SetViewport(screenW, screenH);
    m_UiCamera->SetViewSize(canvasH);
    m_UiCamera->SetPosition(Math::Vec2{ canvasW * 0.5f, canvasH * 0.5f });
    m_UiCamera->SetRotation(Math::Quat::Identity());
    m_UiCamera->zoom     = 1.0f;
    m_UiCamera->MakeMain();

    // Канвас знает только про Graphic-абстракцию: каждый Image/Text/...
    // получает GraphicContext с обоими батчами и сам решает, в какой класть.
    // Images flush первыми, SDF-текст - поверх.
    GraphicContext ctx;
    ctx.spriteBatch  = m_Batch.get();
    ctx.sdfTextBatch = m_TextBatch.get();
    ctx.pixelsPerUnit = scale;   // canvas (0,0) = пиксель экрана (0,0)

    m_Batch->Begin();
    if (m_TextBatch) m_TextBatch->Begin();
    for (auto* child : GetChildren()) RenderNode(child, ctx);
    m_Batch->End();
    if (m_TextBatch) m_TextBatch->End();

    Graphics::SetMainCamera(prevMain);
}

void Canvas::RenderNode(GameObject* node, GraphicContext& ctx) {
    if (!node || !node->IsAlive()) return;
    // Unity-parity: inactive GameObject (и весь его subtree) не рендерится.
    // Без этой проверки SetActive(false) на оверлее не убирает его из кадра -
    // все меню/попапы рисовались бы одновременно.
    if (!node->IsActiveInHierarchy()) return;

    if (auto* rt = node->GetComponent<RectTransform>()) {
        if (auto* g = node->GetComponent<Graphic>()) {
            if (g->IsEnabled()) g->Render(*rt, ctx);  // Behaviour.IsEnabled (Unity-parity)
        }
    }
    for (auto* child : node->GetChildren()) RenderNode(child, ctx);
}

Vec2 Canvas::ScreenToCanvas(Vec2 screen) const {
    if (m_CanvasSize.x <= 0.0f || m_CanvasSize.y <= 0.0f) return { 0.0f, 0.0f };
    if (m_LastScreenW == 0 || m_LastScreenH == 0) return { 0.0f, 0.0f };
    const float sx = m_CanvasSize.x / (float)m_LastScreenW;
    const float sy = m_CanvasSize.y / (float)m_LastScreenH;
    // Input::MousePosition: Y-down (top=0). Canvas: Y-up.
    return { screen.x * sx,
             ((float)m_LastScreenH - screen.y) * sy };
}

namespace {

// Hit-test обхода: рекурсивно ищет самого "верхнего" по порядку рендера
// потомка (т.е. последнего в дереве), у которого rect содержит pt и есть
// IPointerHandler. Возвращает nullptr если ничего не попало.
GameObject* HitTestNode(GameObject* node, Math::Vec2 pt) {
    if (!node || !node->IsAlive()) return nullptr;
    // Неактивный subtree не кликается (Unity-parity): иначе скрытая кнопка
    // «GAME OVER → NEW GAME» ловила бы клики поверх титульного экрана.
    if (!node->IsActiveInHierarchy()) return nullptr;

    // Сначала проверяем детей в обратном порядке (поздние рисуются поверх).
    const auto& kids = node->GetChildren();
    for (auto it = kids.rbegin(); it != kids.rend(); ++it) {
        if (auto* hit = HitTestNode(*it, pt)) return hit;
    }

    auto* rt = node->GetComponent<RectTransform>();
    if (!rt) return nullptr;
    if (!rt->GetRect().Contains(pt)) return nullptr;
    if (!node->GetComponent<IPointerHandler>()) return nullptr;
    return node;
}

} // namespace

GameObject* Canvas::HitTest(Math::Vec2 canvasPoint) const {
    for (auto it = GetChildren().rbegin(); it != GetChildren().rend(); ++it) {
        if (auto* hit = HitTestNode(*it, canvasPoint)) return hit;
    }
    return nullptr;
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
