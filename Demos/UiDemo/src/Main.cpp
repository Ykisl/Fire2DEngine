// Демо UI-системы: Canvas, RectTransform, Image, CanvasScaler.
//
// На экране:
//   - HP-бар, растянутый по нижнему краю — анимация заполнения 0..1.
//   - Круглая иконка в правом верхнем углу — пинн к (1,1).
//   - Центральный logo-rect — медленно вращается.
//
// Переключение режимов CanvasScaler:
//   1 — ConstantPixelSize (1 ref-px = 1 screen-px)
//   2 — ScaleWithScreenSize + Match Width
//   3 — ScaleWithScreenSize + Match Height  (по умолчанию)
//   4 — ScaleWithScreenSize + Match log-blend (0.5)
//   5 — ScaleWithScreenSize + Expand
//   6 — ScaleWithScreenSize + Shrink
//
// Меняй размер окна и нажимай 1-6 — видно, как каждый режим реагирует.

#include <Fire2D/Fire2D.h>

#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {

// Круглая текстура с мягким альфа-краем — для score-иконки.
std::shared_ptr<Graphics::Texture> MakeCircleTex() {
    constexpr int N = 64;
    std::vector<uint32_t> px(N * N);
    const float cx = (N - 1) * 0.5f;
    for (int y = 0; y < N; ++y) {
        for (int x = 0; x < N; ++x) {
            const float dx = x - cx, dy = y - cx;
            const float r = std::sqrt(dx * dx + dy * dy) / cx;
            const float a = Clamp(1.0f - r, 0.0f, 1.0f);
            const uint8_t ai = (uint8_t)(a * 255.0f);
            px[y * N + x] = ((uint32_t)ai << 24) | 0x00FFFFFFu;
        }
    }
    Graphics::TextureOptions o; o.flipY = false;
    o.minFilter = RHI::TextureFilter::Linear;
    return Graphics::Texture::FromPixels(px.data(), N, N, RHI::PixelFormat::RGBA8, o);
}

} // namespace

// Заполнение HP-бара — анимация 0..1..0 через Mathf::PingPong.
// Меняет sizeDelta.x → ширина rect'а пульсирует, цвет красно-оранжевый.
// Максимальную ширину забирает из parent RectTransform каждый кадр —
// при ресайзе окна она корректно подстраивается.
class HpFill : public GameObject {
public:
    void OnUpdate(float dt) override {
        m_T += dt;
        const float hp = Mathf::PingPong(m_T * 0.35f, 1.0f); // 0..1..0..1...

        auto* rt = GetComponent<RectTransform>();
        if (!rt) return;

        float maxWidth = 800.0f;
        if (auto* parent = GetParent()) {
            if (auto* prt = parent->GetComponent<RectTransform>()) {
                maxWidth = Math::Max(0.0f, prt->size().x - 8.0f);
            }
        }
        rt->sizeDelta.x = hp * maxWidth;

        if (auto* img = GetComponent<Image>()) {
            // Зелёный → жёлтый → красный по HP.
            const float r = Mathf::Lerp(1.0f, 0.2f, hp);
            const float g = Mathf::Lerp(0.2f, 0.8f, hp);
            img->color = { r, g, 0.2f, 1.0f };
        }
    }
private:
    float m_T = 0.0f;
};

// Центральный logo — медленно вращается. Демонстрирует localRotation на UI.
class CenterLogo : public GameObject {
public:
    void OnUpdate(float dt) override {
        if (auto* rt = GetComponent<RectTransform>())
            rt->localRotation += dt * 0.5f;
    }
};

// Переключатель режимов CanvasScaler — слушает клавиши 1..6, логирует выбор.
class ScalerSwitcher : public GameObject {
public:
    explicit ScalerSwitcher(Canvas* canvas) : m_Canvas(canvas) {}

    void OnUpdate(float /*dt*/) override {
        if (!m_Canvas) return;
        using namespace Input;
        if (IsKeyPressed(Key::Num1)) Apply(UiScaleMode::ConstantPixelSize,
                                            ScreenMatchMode::MatchWidthOrHeight, 0.0f,
                                            "ConstantPixelSize");
        if (IsKeyPressed(Key::Num2)) Apply(UiScaleMode::ScaleWithScreenSize,
                                            ScreenMatchMode::MatchWidthOrHeight, 0.0f,
                                            "ScaleWithScreenSize + MatchWidth");
        if (IsKeyPressed(Key::Num3)) Apply(UiScaleMode::ScaleWithScreenSize,
                                            ScreenMatchMode::MatchWidthOrHeight, 1.0f,
                                            "ScaleWithScreenSize + MatchHeight");
        if (IsKeyPressed(Key::Num4)) Apply(UiScaleMode::ScaleWithScreenSize,
                                            ScreenMatchMode::MatchWidthOrHeight, 0.5f,
                                            "ScaleWithScreenSize + Match log-blend");
        if (IsKeyPressed(Key::Num5)) Apply(UiScaleMode::ScaleWithScreenSize,
                                            ScreenMatchMode::Expand, 0.5f,
                                            "ScaleWithScreenSize + Expand");
        if (IsKeyPressed(Key::Num6)) Apply(UiScaleMode::ScaleWithScreenSize,
                                            ScreenMatchMode::Shrink, 0.5f,
                                            "ScaleWithScreenSize + Shrink");
    }
private:
    void Apply(UiScaleMode m, ScreenMatchMode sm, float match, const char* label) {
        m_Canvas->uiScaleMode        = m;
        m_Canvas->screenMatchMode    = sm;
        m_Canvas->matchWidthOrHeight = match;
        FIRE2D_INFO(std::string("CanvasScaler: ") + label);
    }
    Canvas* m_Canvas;
};

// Score-иконка слегка пульсирует — добавим жизни углу.
class PulseIcon : public GameObject {
public:
    void OnUpdate(float dt) override {
        m_T += dt;
        const float s = Mathf::Lerp(0.9f, 1.0f, Mathf::PingPong(m_T * 1.2f, 1.0f));
        if (auto* rt = GetComponent<RectTransform>())
            rt->localScale = { s, s };
    }
private:
    float m_T = 0.0f;
};

class UiScene : public Scene {
public:
    void OnLoad() override {
        clearColor = { 0.08f, 0.08f, 0.12f, 1.0f };

        // Основная камера сцены — пустая, нужна только чтобы Canvas мог
        // взять её viewport как размер окна.
        Instantiate<GameObject>()->AddComponent<Camera>(2.0f)->MakeMain();

        auto* canvas = Instantiate<Canvas>();
        canvas->referenceResolution = { 1920.0f, 1080.0f };
        canvas->uiScaleMode         = UiScaleMode::ScaleWithScreenSize;
        canvas->screenMatchMode     = ScreenMatchMode::MatchWidthOrHeight;
        canvas->matchWidthOrHeight  = 1.0f; // lock-height — высота канваса = 1080

        Instantiate<ScalerSwitcher>(canvas); // клавиши 1..6 меняют режим

        // ---- HP-бар (растянут по нижней кромке, анкоры 0..1 по X) ---------
        // anchorMin.x=0, anchorMax.x=1 → ширина следует за canvas width:
        //   final.width = canvasW * (1-0) + sizeDelta.x = canvasW - 120
        // 60-px отступ по краям, фиксированная высота 40.
        auto* hpBg = Instantiate<GameObject>();
        hpBg->SetParent(canvas);
        {
            auto* rt = hpBg->AddComponent<RectTransform>();
            rt->anchorMin = { 0.0f, 0.0f };
            rt->anchorMax = { 1.0f, 0.0f };
            rt->pivot     = { 0.5f, 0.0f };
            rt->sizeDelta = { -120.0f, 40.0f };
            rt->anchoredPosition = { 0.0f, 20.0f };

            auto* img = hpBg->AddComponent<Image>();
            img->color = { 0.12f, 0.12f, 0.18f, 0.95f };
        }

        // Заполнение HP — child подложки. anchors (0, 0)–(0, 1) +
        // pivot (0, 0.5): прижато к левому краю, по вертикали растянуто.
        // sizeDelta.x ставится в OnUpdate каждый кадр исходя из реальной
        // ширины подложки (resize-aware).
        auto* hpFill = Instantiate<HpFill>();
        hpFill->SetParent(hpBg);
        {
            auto* rt = hpFill->AddComponent<RectTransform>();
            rt->anchorMin = { 0.0f, 0.0f };
            rt->anchorMax = { 0.0f, 1.0f };
            rt->pivot     = { 0.0f, 0.5f };
            rt->sizeDelta = { 0.0f, -8.0f };
            rt->anchoredPosition = { 4.0f, 0.0f };

            hpFill->AddComponent<Image>();
        }

        // ---- Иконка в правом верхнем углу ----------------------------------
        auto* score = Instantiate<PulseIcon>();
        score->SetParent(canvas);
        {
            auto* rt = score->AddComponent<RectTransform>();
            rt->anchorMin = { 1.0f, 1.0f };
            rt->anchorMax = { 1.0f, 1.0f };
            rt->pivot     = { 1.0f, 1.0f };
            rt->sizeDelta = { 96.0f, 96.0f };
            rt->anchoredPosition = { -24.0f, -24.0f };

            auto* img = score->AddComponent<Image>();
            img->texture = MakeCircleTex();
            img->color   = { 1.0f, 0.85f, 0.25f, 1.0f };
        }

        // ---- Центральный logo ----------------------------------------------
        auto* logo = Instantiate<CenterLogo>();
        logo->SetParent(canvas);
        {
            auto* rt = logo->AddComponent<RectTransform>();
            rt->anchorMin = { 0.5f, 0.5f };
            rt->anchorMax = { 0.5f, 0.5f };
            rt->pivot     = { 0.5f, 0.5f };
            rt->sizeDelta = { 420.0f, 180.0f };
            rt->anchoredPosition = { 0.0f, 60.0f };

            auto* img = logo->AddComponent<Image>();
            img->color = { 0.32f, 0.58f, 1.0f, 0.9f };
        }
    }
};

class Game : public Application {
public:
    Game() : Application({ "Fire2D — UI Canvas demo (resize + keys 1..6)", 1280, 720 }) {}
    void OnInit() override { LoadScene(std::make_unique<UiScene>()); }
};

int main(int, char**) { Game{}.Run(); return 0; }
