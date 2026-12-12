// Демо UI-системы: Canvas, RectTransform, Image, CanvasScaler.
//
// На экране:
//   - HP-бар, растянутый по нижнему краю - анимация заполнения 0..1.
//   - Круглая иконка в правом верхнем углу - пинн к (1,1).
//   - Центральный logo-rect - медленно вращается.
//
// Переключение режимов CanvasScaler:
//   1 - ConstantPixelSize (1 ref-px = 1 screen-px)
//   2 - ScaleWithScreenSize + Match Width
//   3 - ScaleWithScreenSize + Match Height  (по умолчанию)
//   4 - ScaleWithScreenSize + Match log-blend (0.5)
//   5 - ScaleWithScreenSize + Expand
//   6 - ScaleWithScreenSize + Shrink
//
// Меняй размер окна и нажимай 1-6 - видно, как каждый режим реагирует.

#include <Fire2D/Fire2D.h>
#include <Fire2D/IO/AsyncManifestLoader.h>
#ifdef __ANDROID__
    #include <Fire2D/Platform/Android.h>
    #include <Fire2D/Platform/AndroidPlugins.h>
#endif
#include <Fire2D/Scene/SpriteAnimator.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

using namespace Fire2D;
using namespace Fire2D::UI;
using namespace Fire2D::Math;

namespace {

// Круглая текстура с мягким альфа-краем - для score-иконки.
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
    Graphics::TextureOptions o;
    o.minFilter = RHI::TextureFilter::Linear;
    return Graphics::Texture::FromPixels(px.data(), N, N, RHI::PixelFormat::RGBA8, o);
}

} // namespace

// Заполнение HP-бара - анимация 0..1..0 через Mathf::PingPong.
// Меняет sizeDelta.x → ширина rect'а пульсирует, цвет красно-оранжевый.
// Максимальную ширину забирает из parent RectTransform каждый кадр -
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

// Центральный logo - медленно вращается. Демонстрирует localRotation на UI.
class CenterLogo : public GameObject {
public:
    void OnUpdate(float dt) override {
        if (auto* rt = GetComponent<RectTransform>()) {
            // RectTransform поддерживает полный Quat-rotation (Unity-parity);
            // SetRotation2D даёт удобный float Z-axis path для 2D UI.
            rt->SetRotation2D(rt->Rotation2D() + dt * 0.5f);
        }
    }
};

// Переключатель режимов CanvasScaler - слушает клавиши 1..6, логирует выбор.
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

// Score-иконка слегка пульсирует - добавим жизни углу.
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
        // Основная камера сцены - пустая, нужна только чтобы Canvas мог
        // взять её viewport как размер окна.
        auto* cam = Camera::CreateOrthographic(*this, 2.0f);
        cam->backgroundColor = { 0.08f, 0.08f, 0.12f, 1.0f };

        // Шрифт. CMake-цели fire2d_add_font + fire2d_add_pack пекут
        // SegoeUI.fnt и упаковывают в UiDemo.fres рядом с .exe.
        // STRIP_EXT в fire2d_add_pack убирает .fnt в имени entry, поэтому
        // в runtime обращаемся как "fres://SegoeUI" (Unity-style).
        auto font = Assets::LoadFont("fres://SegoeUI");

        auto* canvas = Instantiate<Canvas>();
        canvas->referenceResolution = { 1920.0f, 1080.0f };
        canvas->uiScaleMode         = UiScaleMode::ScaleWithScreenSize;
        canvas->screenMatchMode     = ScreenMatchMode::MatchWidthOrHeight;
        canvas->matchWidthOrHeight  = 1.0f; // lock-height - высота канваса = 1080

        Instantiate<ScalerSwitcher>(canvas); // клавиши 1..6 меняют режим

        // EventSystem обязателен для UI-кликов/hover (как в Unity).
        Instantiate<EventSystem>();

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

        // Заполнение HP - child подложки. anchors (0, 0)-(0, 1) +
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
            // Pre-baked .ftex из .fres - F2DT magic, mipchain, без
            // stb_image-decode на runtime.
            img->texture = Assets::LoadTexture("fres://Sprites/TestCircle");
            img->color   = { 1.0f, 1.0f, 1.0f, 1.0f };
        }

        // ---- Sprite atlas demo (3 фигуры из одного атласа) ----------------
        // Атлас "shapes" уже preload'нут через manifest → его sprite'ы auto-
        // зарегистрированы в global registry. Никаких LoadSpriteAtlas/
        // texture/uvRect руками - `Assets::GetSprite("name")` + SetSprite.
        // Расположение: нижний центр, над HP-баром.
        // Tween: каждая фигура получает infinite Yoyo Scale-пульсацию с
        // лёгким phase-shift'ом через SetDelay - выглядит как волна.
        const char* names[3] = { "circle", "square", "triangle" };
        for (int i = 0; i < 3; ++i) {
            auto* go = Instantiate<GameObject>();
            go->SetParent(canvas);
            auto* rt = go->AddComponent<RectTransform>();
            rt->anchorMin = { 0.5f, 0.0f };
            rt->anchorMax = { 0.5f, 0.0f };
            rt->pivot     = { 0.5f, 0.0f };
            rt->sizeDelta = { 80.0f, 80.0f };
            // HP-бар: высота 40 + offset 20 = 60 от низа. Поднимаем спрайты на 80.
            rt->anchoredPosition = { (i - 1) * 100.0f, 80.0f };

            auto* img = go->AddComponent<Image>();
            if (const auto* spr = Assets::GetSprite(names[i])) {
                img->SetSprite(*spr);
            }
            img->color = { 1.0f, 1.0f, 1.0f, 1.0f };

            // Tween: каждая фигура пульсирует localScale 1.0→1.25 с
            // phase-shift'ом. GetRect() применяет localScale вокруг pivot,
            // поэтому видно реальное визуальное масштабирование.
            using namespace Fire2D::Animation;
            Tween::RectScale(*rt, { 1.25f, 1.25f }, 0.6f)
                .SetEase(Easing::InOutSine)
                .SetLoops(-1, TweenLoopType::Yoyo)
                .SetDelay(i * 0.2f);
        }

        // ---- Animator FSM demo (idle → walk → spin → idle, auto-transitions) ----
        // Большая фигура слева от sprite-ряда, циклически проходит 3 state'а
        // на основе exit-time transitions. Демонстрирует:
        //  - States с собственными SpriteAnimation'ами
        //  - hasExitTime: ждёт пока state отыграет полностью, потом switch
        //  - Drives sibling SpriteAnimator (Animator не дублирует frame-advance)
        {
            auto* go = Instantiate<GameObject>();
            go->SetParent(canvas);
            auto* rt = go->AddComponent<RectTransform>();
            rt->anchorMin = { 0.5f, 0.0f };
            rt->anchorMax = { 0.5f, 0.0f };
            rt->pivot     = { 0.5f, 0.0f };
            rt->sizeDelta = { 120.0f, 120.0f };
            rt->anchoredPosition = { -240.0f, 70.0f };
            go->AddComponent<Image>();
            go->AddComponent<SpriteAnimator>();  // обязательно - Animator его драйверит

            auto idle = Graphics::SpriteAnimation::FromNames(
                { "circle" }, 1.0f, Graphics::AnimationLoopMode::Loop);
            auto walk = Graphics::SpriteAnimation::FromNames(
                { "circle", "square" }, 4.0f, Graphics::AnimationLoopMode::Loop);
            auto spin = Graphics::SpriteAnimation::FromNames(
                { "circle", "square", "triangle" }, 6.0f, Graphics::AnimationLoopMode::Loop);

            auto* fsm = go->AddComponent<Animator>();
            fsm->AddState("idle", idle);
            fsm->AddState("walk", walk);
            fsm->AddState("spin", spin);
            fsm->SetDefaultState("idle");
            // Цикл: каждое state длится 2 секунды, потом переход.
            fsm->AddTransition("idle", "walk",
                [](const Animator& a) { return a.StateTime() > 2.0f; });
            fsm->AddTransition("walk", "spin",
                [](const Animator& a) { return a.StateTime() > 2.0f; });
            fsm->AddTransition("spin", "idle",
                [](const Animator& a) { return a.StateTime() > 2.0f; });
        }

        // ---- Sequence demo (Append + Interval + Insert + Loops) -----------
        // Симметрично справа от SpriteAnimator: 120×120 image со сложным
        // tween-сценарием через Sequence.
        {
            auto* go = Instantiate<GameObject>();
            go->SetParent(canvas);
            auto* rt = go->AddComponent<RectTransform>();
            rt->anchorMin = { 0.5f, 0.0f };
            rt->anchorMax = { 0.5f, 0.0f };
            rt->pivot     = { 0.5f, 0.0f };
            rt->sizeDelta = { 120.0f, 120.0f };
            rt->anchoredPosition = { 240.0f, 70.0f };

            auto* img = go->AddComponent<Image>();
            if (auto* s = Assets::GetSprite("circle")) img->SetSprite(*s);
            img->color = { 1.0f, 1.0f, 1.0f, 1.0f };

            using namespace Fire2D::Animation;
            // Timeline через RectSize (sizeDelta - Canvas reading):
            //   0.0 - size-up 120→170 (OutBack) ║ color → red (parallel, Insert)
            //   0.5 - hold 0.3s
            //   0.8 - size-down 170→120 (InQuad) ║ color → white (parallel)
            //   1.3 - hold 0.5s
            //   loop infinite
            Sequence()
                .Append        (Tween::RectSize(*rt, { 170.0f, 170.0f }, 0.5f).SetEase(Easing::OutBack))
                .Insert  (0.0f, Tween::Color   (*img, { 1.0f, 0.4f, 0.4f, 1.0f }, 0.5f))
                .AppendInterval(0.3f)
                .Append        (Tween::RectSize(*rt, { 120.0f, 120.0f }, 0.5f).SetEase(Easing::InQuad))
                .Insert  (0.8f, Tween::Color   (*img, { 1.0f, 1.0f, 1.0f, 1.0f }, 0.5f))
                .AppendInterval(0.5f)
                .SetLoops(-1, TweenLoopType::Restart);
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

            // Текст поверх логотипа - RectTransform с тем же rect'ом
            // (anchorMin=anchorMax=(0,0), full stretch внутри parent'а).
            if (font) {
                auto* label = Instantiate<GameObject>();
                label->SetParent(logo);
                auto* lrt = label->AddComponent<RectTransform>();
                lrt->anchorMin = { 0.0f, 0.0f };
                lrt->anchorMax = { 1.0f, 1.0f };
                lrt->pivot     = { 0.5f, 0.5f };
                lrt->sizeDelta = { 0.0f, 0.0f };
                lrt->anchoredPosition = { 0.0f, 0.0f };

                auto* t = label->AddComponent<Text>();
                t->font     = font;
                t->text     = "Fire2D";
                t->color    = { 1.0f, 1.0f, 1.0f, 1.0f };
                t->fontSize = 90.0f;
                t->alignH   = TextAlign::Center;
                t->alignV   = VertAlign::Middle;
            }
        }

        // ---- Кликабельная кнопка под logo ---------------------------------
        // Hover меняет цвет, click пишет в лог. Демонстрирует Button + Selectable
        // + EventSystem.
        auto* btnGo = Instantiate<GameObject>();
        btnGo->name = "ResetButton";
        btnGo->SetParent(canvas);
        {
            auto* rt = btnGo->AddComponent<RectTransform>();
            rt->anchorMin = { 0.5f, 0.5f };
            rt->anchorMax = { 0.5f, 0.5f };
            rt->pivot     = { 0.5f, 0.5f };
            rt->sizeDelta = { 280.0f, 70.0f };
            rt->anchoredPosition = { 0.0f, -100.0f };

            auto* img = btnGo->AddComponent<Image>();
            img->color = { 0.20f, 0.55f, 0.30f, 1.0f }; // green

            auto* btn = btnGo->AddComponent<Button>();
            btn->targetGraphic = img;
            btn->normalColor   = { 0.20f, 0.55f, 0.30f, 1.0f };
            btn->hoverColor    = { 0.30f, 0.75f, 0.45f, 1.0f };
            btn->pressedColor  = { 0.15f, 0.40f, 0.22f, 1.0f };
            btn->selectedColor = btn->normalColor; // не "светимся" после клика
            btn->onClick = [canvas]{
                FIRE2D_INFO("Button clicked!  (resetting scaler to MatchHeight)");
                canvas->uiScaleMode        = UiScaleMode::ScaleWithScreenSize;
                canvas->screenMatchMode    = ScreenMatchMode::MatchWidthOrHeight;
                canvas->matchWidthOrHeight = 1.0f;
            };

            if (font) {
                auto* label = Instantiate<GameObject>();
                label->SetParent(btnGo);
                auto* lrt = label->AddComponent<RectTransform>();
                lrt->anchorMin = { 0.0f, 0.0f };
                lrt->anchorMax = { 1.0f, 1.0f };
                lrt->pivot     = { 0.5f, 0.5f };
                lrt->sizeDelta = { 0.0f, 0.0f };
                lrt->anchoredPosition = { 0.0f, 0.0f };

                auto* t = label->AddComponent<Text>();
                t->font     = font;
                t->text     = "Reset scaler";
                t->color    = { 1.0f, 1.0f, 1.0f, 1.0f };
                t->fontSize = 32.0f;
                t->alignH   = TextAlign::Center;
                t->alignV   = VertAlign::Middle;
            }
        }

        // ---- Подсказки по управлению - над логотипом, top-center ----------
        if (font) {
            auto* hint = Instantiate<GameObject>();
            hint->SetParent(canvas);
            auto* rt = hint->AddComponent<RectTransform>();
            rt->anchorMin = { 0.5f, 1.0f };
            rt->anchorMax = { 0.5f, 1.0f };
            rt->pivot     = { 0.5f, 1.0f };
            rt->sizeDelta = { 900.0f, 120.0f };
            rt->anchoredPosition = { 0.0f, -30.0f };

            auto* t = hint->AddComponent<Text>();
            t->font      = font;
            t->richText  = true;
            t->text      =
                "<b><color=#FFFFFF>Resize window</color></b> + "
                "<i><color=#FFD050>press 1..6</color></i> to switch CanvasScaler\n"
                "<size=22>"
                "<color=#80FF80><b>1</b></color>=PixelSize  "
                "<color=#80FF80><b>2</b></color>=MatchW  "
                "<color=#80FF80><b>3</b></color>=MatchH  "
                "<color=#80FF80><b>4</b></color>=Blend  "
                "<color=#80FF80><b>5</b></color>=Expand  "
                "<color=#80FF80><b>6</b></color>=Shrink"
                "</size>";
            t->color     = { 0.75f, 0.85f, 1.0f, 1.0f };
            t->fontSize  = 28.0f;
            t->alignH    = TextAlign::Center;
            t->alignV    = VertAlign::Top;
        }

        // ---- HorizontalLayoutGroup: ряд цветных "чипов" слева ------------
        auto* row = Instantiate<UI::HorizontalLayoutGroup>();
        row->name = "ChipRow";
        row->SetParent(canvas);
        row->spacing = 12.0f;
        row->padding = UI::LayoutPadding(8.0f);
        row->hAlign  = UI::HorizontalLayoutGroup::HAlign::Left;
        row->vAlign  = UI::HorizontalLayoutGroup::VAlign::Middle;
        {
            auto* rt = row->AddComponent<RectTransform>();
            rt->anchorMin = { 0.0f, 1.0f };
            rt->anchorMax = { 0.0f, 1.0f };
            rt->pivot     = { 0.0f, 1.0f };
            rt->sizeDelta = { 560.0f, 70.0f };
            rt->anchoredPosition = { 30.0f, -180.0f };

            // Контейнер виден слабым background'ом - для наглядности.
            auto* bg = row->AddComponent<Image>();
            bg->color = { 1.0f, 1.0f, 1.0f, 0.08f };
        }
        {
            const Color cols[5] = {
                { 0.95f, 0.30f, 0.30f, 1.0f },
                { 0.95f, 0.60f, 0.20f, 1.0f },
                { 0.95f, 0.85f, 0.20f, 1.0f },
                { 0.30f, 0.80f, 0.40f, 1.0f },
                { 0.30f, 0.60f, 0.95f, 1.0f },
            };
            for (int i = 0; i < 5; ++i) {
                auto* chip = Instantiate<GameObject>();
                chip->SetParent(row);
                auto* crt = chip->AddComponent<RectTransform>();
                crt->sizeDelta = { 100.0f, 50.0f };
                auto* img = chip->AddComponent<Image>();
                img->color = cols[i];
            }
        }

        // ---- GridLayoutGroup: сетка 4×3 квадратов справа -----------------
        auto* grid = Instantiate<UI::GridLayoutGroup>();
        grid->name = "GridDemo";
        grid->SetParent(canvas);
        grid->padding   = UI::LayoutPadding(10.0f);
        grid->spacingXY = { 8.0f, 8.0f };
        grid->cellSize  = { 70.0f, 70.0f };
        grid->constraint = UI::GridLayoutGroup::Constraint::FixedColumns;
        grid->constraintCount = 4;
        {
            auto* rt = grid->AddComponent<RectTransform>();
            rt->anchorMin = { 1.0f, 1.0f };
            rt->anchorMax = { 1.0f, 1.0f };
            rt->pivot     = { 1.0f, 1.0f };
            rt->sizeDelta = { 4 * 70.0f + 3 * 8.0f + 20.0f,
                              3 * 70.0f + 2 * 8.0f + 20.0f };
            rt->anchoredPosition = { -30.0f, -180.0f };

            auto* bg = grid->AddComponent<Image>();
            bg->color = { 1.0f, 1.0f, 1.0f, 0.08f };
        }
        for (int i = 0; i < 12; ++i) {
            auto* cell = Instantiate<GameObject>();
            cell->SetParent(grid);
            cell->AddComponent<RectTransform>(); // sizeDelta override'нется в Layout
            auto* img = cell->AddComponent<Image>();
            const float t = (float)i / 11.0f;
            img->color = { 0.3f + 0.5f * t, 0.4f, 0.9f - 0.5f * t, 1.0f };
        }

        // ---- VerticalLayoutGroup + ContentSizeFitter ----------------------
        // Размер контейнера НЕ задаётся вручную - ContentSizeFitter подгоняет
        // sizeDelta под сумму sizeDelta'ов детей + padding/spacing. Прижато к
        // bottom-right; растёт ВВЕРХ-ЛЕВО по мере добавления пунктов.
        auto* col = Instantiate<UI::VerticalLayoutGroup>();
        col->name = "AutoColumn";
        col->SetParent(canvas);
        col->padding = UI::LayoutPadding(10.0f);
        col->spacing = 6.0f;
        col->hAlign  = UI::VerticalLayoutGroup::HAlign::Center;
        col->vAlign  = UI::VerticalLayoutGroup::VAlign::Top;
        {
            auto* rt = col->AddComponent<RectTransform>();
            // Pinpoint в правый нижний угол; pivot тоже (1,0) - чтобы при
            // изменении sizeDelta колонка росла вверх-влево от уголка.
            rt->anchorMin = { 1.0f, 0.0f };
            rt->anchorMax = { 1.0f, 0.0f };
            rt->pivot     = { 1.0f, 0.0f };
            rt->anchoredPosition = { -30.0f, 80.0f };
            // sizeDelta НЕ задаём - fitter переопределит.

            auto* bg = col->AddComponent<Image>();
            bg->color = { 1.0f, 1.0f, 1.0f, 0.10f };

            col->AddComponent<UI::ContentSizeFitter>()
                ->SetFit(UI::ContentSizeFitter::Fit::PreferredSize);
        }
        const Color colColors[4] = {
            { 0.4f, 0.7f, 1.0f, 1.0f },
            { 0.5f, 0.9f, 0.4f, 1.0f },
            { 1.0f, 0.5f, 0.4f, 1.0f },
            { 0.9f, 0.5f, 0.9f, 1.0f },
        };
        for (int i = 0; i < 4; ++i) {
            auto* row2 = Instantiate<GameObject>();
            row2->SetParent(col);
            auto* rrt = row2->AddComponent<RectTransform>();
            rrt->sizeDelta = { 160.0f, 36.0f };
            auto* img = row2->AddComponent<Image>();
            img->color = colColors[i];
        }

        // ---- Toggle + Slider + Scrollbar - слева внизу --------------------
        // Контейнер VerticalLayoutGroup с авто-фиттером.
        auto* controlsCol = Instantiate<UI::VerticalLayoutGroup>();
        controlsCol->name = "Controls";
        controlsCol->SetParent(canvas);
        controlsCol->padding = UI::LayoutPadding(12.0f);
        controlsCol->spacing = 14.0f;
        controlsCol->hAlign  = UI::VerticalLayoutGroup::HAlign::Left;
        controlsCol->vAlign  = UI::VerticalLayoutGroup::VAlign::Top;
        {
            auto* rt = controlsCol->AddComponent<RectTransform>();
            rt->anchorMin = { 0.0f, 0.0f };
            rt->anchorMax = { 0.0f, 0.0f };
            rt->pivot     = { 0.0f, 0.0f };
            rt->anchoredPosition = { 30.0f, 100.0f };
            auto* bg = controlsCol->AddComponent<Image>();
            bg->color = { 1.0f, 1.0f, 1.0f, 0.08f };
            controlsCol->AddComponent<UI::ContentSizeFitter>()
                ->SetFit(UI::ContentSizeFitter::Fit::PreferredSize);
        }

        // ---- Toggle ----
        {
            auto* togGo = Instantiate<GameObject>();
            togGo->SetParent(controlsCol);
            togGo->AddComponent<RectTransform>()->sizeDelta = { 32.0f, 32.0f };
            auto* bg = togGo->AddComponent<Image>();
            bg->color = { 0.25f, 0.25f, 0.30f, 1.0f };

            // Checkmark - child Image, скрывается/показывается по isOn.
            auto* mark = Instantiate<GameObject>();
            mark->SetParent(togGo);
            auto* mrt = mark->AddComponent<RectTransform>();
            mrt->anchorMin = { 0.0f, 0.0f };
            mrt->anchorMax = { 1.0f, 1.0f };
            mrt->pivot     = { 0.5f, 0.5f };
            mrt->sizeDelta = { -8.0f, -8.0f }; // inset 4px
            auto* markImg = mark->AddComponent<Image>();
            markImg->color = { 0.4f, 0.9f, 0.5f, 1.0f };

            auto* tog = togGo->AddComponent<Toggle>();
            tog->targetGraphic = bg;
            tog->normalColor   = { 0.25f, 0.25f, 0.30f, 1.0f };
            tog->hoverColor    = { 0.35f, 0.35f, 0.40f, 1.0f };
            tog->pressedColor  = tog->hoverColor;  // без press-flash'а - состояние
                                                    // показывает checkmark, а не bg
            tog->selectedColor = tog->normalColor; // не "светимся" после клика
            tog->checkmark     = markImg;
            tog->isOn          = true;
            tog->onValueChanged = [](bool on) {
                FIRE2D_INFO(std::string("Toggle: ") + (on ? "ON" : "OFF"));
            };
        }

        // ---- Slider 0..100 ----
        {
            auto* sliderGo = Instantiate<GameObject>();
            sliderGo->SetParent(controlsCol);
            sliderGo->AddComponent<RectTransform>()->sizeDelta = { 240.0f, 20.0f };
            auto* trackImg = sliderGo->AddComponent<Image>();
            trackImg->color = { 0.25f, 0.25f, 0.30f, 1.0f };

            // Handle - child Image.
            auto* handle = Instantiate<GameObject>();
            handle->SetParent(sliderGo);
            auto* hrt = handle->AddComponent<RectTransform>();
            hrt->sizeDelta = { 24.0f, 28.0f };
            auto* hImg = handle->AddComponent<Image>();
            hImg->color = { 0.85f, 0.6f, 0.2f, 1.0f };

            auto* slider = sliderGo->AddComponent<Slider>();
            // Тинт-target = handle (track остаётся тёмным). Цвета в орandже-
            // гамме под исходный hImg.
            slider->targetGraphic = hImg;
            slider->normalColor   = { 0.85f, 0.60f, 0.20f, 1.0f };
            slider->hoverColor    = { 1.00f, 0.75f, 0.30f, 1.0f };
            slider->pressedColor  = { 0.65f, 0.45f, 0.10f, 1.0f };
            slider->selectedColor = slider->normalColor;
            slider->handleRect    = hrt;
            slider->minValue      = 0.0f;
            slider->maxValue      = 100.0f;
            slider->value         = 50.0f;
            slider->onValueChanged = [](float v) {
                FIRE2D_INFO("Slider value=" + std::to_string((int)v));
            };
        }

        // ---- Scrollbar (вертикальный) ----
        {
            auto* sbGo = Instantiate<GameObject>();
            sbGo->SetParent(controlsCol);
            sbGo->AddComponent<RectTransform>()->sizeDelta = { 24.0f, 160.0f };
            auto* trackImg = sbGo->AddComponent<Image>();
            trackImg->color = { 0.25f, 0.25f, 0.30f, 1.0f };

            auto* handle = Instantiate<GameObject>();
            handle->SetParent(sbGo);
            auto* hrt = handle->AddComponent<RectTransform>();
            auto* hImg = handle->AddComponent<Image>();
            hImg->color = { 0.4f, 0.7f, 1.0f, 1.0f };

            auto* sb = sbGo->AddComponent<Scrollbar>();
            // Тинтим handle (синий), track оставляем тёмным.
            sb->targetGraphic = hImg;
            sb->normalColor   = { 0.40f, 0.70f, 1.00f, 1.0f };
            sb->hoverColor    = { 0.55f, 0.85f, 1.00f, 1.0f };
            sb->pressedColor  = { 0.25f, 0.55f, 0.85f, 1.0f };
            sb->selectedColor = sb->normalColor;
            sb->handleRect    = hrt;
            sb->direction     = Scrollbar::Direction::BottomToTop;
            sb->size          = 0.3f;
            sb->value         = 0.0f;
            sb->onValueChanged = [](float v) {
                FIRE2D_INFO("Scrollbar value=" +
                            std::to_string((int)(v * 100.0f)) + "%");
            };
        }

#ifdef __ANDROID__
        // Минимальная touch-цель 48 dp. Расширяем только hit area: визуальный
        // размер, layout и позиции контролов остаются прежними.
        const float density = Platform::GetAndroidDensityScale();
        const float outputHeight = (float)GetApplication()->GetGraphicsOutput().Height();
        const float canvasScale = outputHeight / canvas->referenceResolution.y;
        const float target = 48.0f * density / std::max(canvasScale, 0.0001f);
        for (Selectable* selectable : Selectable::AllSelectables()) {
            auto* rt = selectable->gameObject->GetComponent<RectTransform>();
            if (!rt) continue;
            const Rect rect = rt->GetRect();
            rt->hitSlop = {
                std::max(0.0f, (target - rect.width) * 0.5f),
                std::max(0.0f, (target - rect.height) * 0.5f)
            };
        }
        FIRE2D_INFO("Android touch target: " + std::to_string(target) +
                    " canvas px, density scale=" + std::to_string(density));
#endif
    }
};

// =============================================================================
// LoadingScene - async preload c визуальным progress bar'ом.
//
// 1. Game::OnInit Begin'ит preload "fres://main" - loader живёт в
//    приложении: загруженное он держит, а сцена загрузки уничтожается ДО
//    OnLoad следующей сцены (иначе ассеты протухли бы в слабом кэше).
// 2. Минимальный UI (Canvas + 2 rect'а - bar bg/fill).
// 3. Driver-GameObject в OnUpdate тикает loader, обновляет fill ширину.
// 4. Когда loader done → application->LoadScene(make_unique<UiScene>()).
// =============================================================================

class LoadingDriver : public GameObject {
public:
    LoadingDriver(IO::AsyncManifestLoader& loader, RectTransform* fillRt, float fullWidth)
        : m_Loader(loader), m_FillRt(fillRt), m_FullWidth(fullWidth) {}

    void OnUpdate(float /*dt*/) override {
        if (m_Switched) return;
        m_Loader.Tick();
        const float p = m_Loader.ProgressFraction();
        if (m_FillRt) m_FillRt->sizeDelta.x = m_FullWidth * p;

        if (m_Loader.IsDone()) {
            // Pre-load завершён - переключаемся на главную сцену (в конце кадра).
            GetScene()->GetApplication()->LoadScene(std::make_unique<UiScene>());
            m_Switched = true;
        }
    }

private:
    IO::AsyncManifestLoader& m_Loader;
    RectTransform* m_FillRt;
    float          m_FullWidth;
    bool           m_Switched = false;
};

class LoadingScene : public Scene {
public:
    explicit LoadingScene(IO::AsyncManifestLoader& loader) : m_Loader(loader) {}

    void OnLoad() override {
        auto* cam = Camera::CreateOrthographic(*this, 2.0f);
        cam->backgroundColor = { 0.03f, 0.03f, 0.05f, 1.0f };

        auto* canvas = Instantiate<Canvas>();
        canvas->referenceResolution = { 1920.0f, 1080.0f };
        canvas->uiScaleMode         = UiScaleMode::ScaleWithScreenSize;
        canvas->screenMatchMode     = ScreenMatchMode::MatchWidthOrHeight;
        canvas->matchWidthOrHeight  = 1.0f;

        constexpr float kBarW = 600.0f;
        constexpr float kBarH = 24.0f;

        // BG bar - фиксированный размер, центр canvas'а.
        auto* bg = Instantiate<GameObject>();
        bg->SetParent(canvas);
        {
            auto* rt = bg->AddComponent<RectTransform>();
            rt->anchorMin = rt->anchorMax = { 0.5f, 0.5f };
            rt->pivot     = { 0.5f, 0.5f };
            rt->sizeDelta = { kBarW, kBarH };
            rt->anchoredPosition = { 0.0f, 0.0f };
            auto* img = bg->AddComponent<Image>();
            img->color = { 0.18f, 0.18f, 0.22f, 1.0f };
        }

        // Fill - left-anchored, ширина обновляется драйвером.
        auto* fill = Instantiate<GameObject>();
        fill->SetParent(bg);
        RectTransform* fillRt = nullptr;
        {
            auto* rt = fill->AddComponent<RectTransform>();
            rt->anchorMin = { 0.0f, 0.0f };
            rt->anchorMax = { 0.0f, 1.0f };
            rt->pivot     = { 0.0f, 0.5f };
            rt->sizeDelta = { 0.0f, 0.0f };       // ширина задаётся в Driver
            rt->anchoredPosition = { 0.0f, 0.0f };
            auto* img = fill->AddComponent<Image>();
            img->color = { 0.30f, 0.75f, 0.45f, 1.0f };
            fillRt = rt;
        }

        // Driver - GameObject, Tick'ает loader каждый кадр.
        Instantiate<LoadingDriver>(m_Loader, fillRt, kBarW);
    }

private:
    IO::AsyncManifestLoader& m_Loader;
};

class Game : public Application {
public:
    Game() : Application({ "Fire2D - UI Canvas demo (resize + keys 1..6)", 1280, 720 }) {}

    // OnPreInit - до Window/RHI create. Тут типично читают user settings
    // (ini/json) и применяют к desc. Пример с захардкоженным "settings"
    // объектом - реальная игра читала бы его с диска.
    void OnPreInit(WindowDesc& desc) override {
        // Симулируем "settings.ini":
        struct { uint32_t w = 1280, h = 720; bool fullscreen = false, vsync = true; } settings;
        desc.width      = settings.w;
        desc.height     = settings.h;
        desc.fullscreen = settings.fullscreen;
        desc.vsync      = settings.vsync;
        // desc.title уже = "Fire2D - UI Canvas demo (resize + keys 1..6)" из ctor
    }

    void OnInit() override {
#ifdef __ANDROID__
        Platform::SetAndroidPluginMessageHandler("ui-demo-test", [](const std::string& message) {
            FIRE2D_INFO("Android plugin → game: " + message);
            if (message == "java-ready")
                Platform::SendAndroidPluginMessage("ui-demo-test", "ping");
        });
#endif
        // Подключаем bundle с ассетами демо. Pack-target в CMake сгенерил
        // UiDemo.fres рядом с .exe.
        Assets::MountFres("UiDemo.fres");

        // Стартуем с loading-сцены: показывает progress bar пока
        // AsyncManifestLoader грузит ассеты worker'ами + GL upload'ом на main.
        // Когда preload done - LoadingScene сама переключится на UiScene.
        m_Preload.Begin("fres://main", {}, {});
        LoadScene(std::make_unique<LoadingScene>(m_Preload));
    }

#ifdef __ANDROID__
    void OnApplicationPause(bool paused) override {
        FIRE2D_INFO(paused ? "UiDemo: paused" : "UiDemo: resumed");
    }
    void OnApplicationFocus(bool focused) override {
        FIRE2D_INFO(focused ? "UiDemo: focus gained" : "UiDemo: focus lost");
    }
    void OnLowMemory() override { FIRE2D_WARN("UiDemo: low memory"); }
    void OnShutdown() override {
        Platform::ClearAndroidPluginMessageHandler("ui-demo-test");
    }
#endif

private:
    IO::AsyncManifestLoader m_Preload;   // держит загруженное до UiScene
};

#ifdef __ANDROID__
extern "C" void android_main(android_app* app) {
    Fire2D::Platform::SetAndroidApp(app);
    Game{}.Run();
}
#else
int main(int, char**) { Game{}.Run(); return 0; }
#endif
