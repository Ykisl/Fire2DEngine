// FontDemo - шрифты Fire2D:
//
//   * PixelFont (bitmap) - пиксель-арт шрифт из ЛИСТА ГЛИФОВ (assets/Fonts/
//     PixelFont.png + PixelFont.font: сетка 6x8, порядок символов, базовая линия).
//     Пропорциональный (ширина буквы - по её пикселям), кернинг, строчные берутся
//     из прописных (case_fallback), цветные иконки ♥ ● ★ прямо в тексте.
//   * Title (sdf) - SDF из системного TTF (Windows): плавный масштаб и поворот,
//     rich-text.
//   * HudFont (bitmap, гибрид) - цифры, монетка и сердце из атласа HudSprites
//     (assets/Hud/Hud.png; пиксели не копируются - текстура общая с монетками-
//     спрайтами в мире) + звезда отдельным файлом Star.png (свой атлас шрифта).
//
// На экране:
//   - UI (Canvas 1920x1080, дробный масштаб окна): HUD (HudFont) с сердцами,
//     счётчиком монет и критов, SDF-заголовок, rich-text строка, подсказки клавиш.
//   - Мир: табличка, имя над героем (ходит с дробной скоростью - буквы не
//     "плывут"), монетки (герой их подбирает - счётчик HUD растёт), цифры урона
//     над манекеном, вращающаяся SDF-вывеска.
//
// Клавиши:
//   1 - pixel snap вкл/выкл (выкл: дробный масштаб, буквы дрожат при движении)
//   2 - жирный HUD (растровый bold: глиф + сдвиг на 1 пиксель шрифта)
//   3 - внутреннее разрешение 640x360 (пиксель-арт игра целиком) / окно

#include <Fire2D/Fire2D.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

using namespace Fire2D;
using namespace Fire2D::UI;
using namespace Fire2D::Math;

namespace {

bool g_PixelSnap = true;

uint32_t g_Seed = 12345;
int RandomRange(int lo, int hi) {                     // [lo, hi]
    g_Seed = g_Seed * 1664525u + 1013904223u;
    return lo + int((g_Seed >> 8) % uint32_t(hi - lo + 1));
}

// Цифра урона: всплывает вверх, гаснет, исчезает.
class DamageNumber : public GameObject {
public:
    DamageNumber(std::shared_ptr<Graphics::Font> font, std::string text, Color color, float size, Vec2 at)
        : m_Font(std::move(font)), m_String(std::move(text)), m_Color(color), m_Size(size), m_Start(at) {}

    void OnInit() override {
        transform.SetPosition(m_Start);
        m_Text = AddComponent<TextRenderer>();
        m_Text->font     = m_Font;
        m_Text->text     = m_String;
        m_Text->fontSize = m_Size;
        m_Text->color    = m_Color;
        m_Text->sortingOrder = 10;
    }
    void OnUpdate(float dt) override {
        m_T += dt;
        const float k = m_T / kLife;
        if (k >= 1.0f) { Destroy(); return; }
        // Подъём с замедлением + лёгкий дрейф - позиции дробные на каждом кадре.
        transform.SetPosition(m_Start + Vec2{ 0.35f * k, 1.8f * (1.0f - (1.0f - k) * (1.0f - k)) });
        m_Text->color     = m_Color.WithAlpha(k < 0.6f ? 1.0f : 1.0f - (k - 0.6f) / 0.4f);
        m_Text->pixelSnap = g_PixelSnap;
    }

private:
    static constexpr float kLife = 1.0f;
    std::shared_ptr<Graphics::Font> m_Font;
    std::string   m_String;
    Color         m_Color;
    float         m_Size;
    Vec2          m_Start;
    float         m_T = 0.0f;
    TextRenderer* m_Text = nullptr;
};

GameObject* MakeBox(Scene& s, Vec2 pos, Vec2 size, Color color, int order = 0) {
    auto* go = s.Instantiate<GameObject>();
    go->transform.SetPosition(pos);
    auto* sr = go->AddComponent<SpriteRenderer>();
    sr->texture      = Graphics::Texture::White();
    sr->size         = size;
    sr->color        = color;
    sr->sortingOrder = order;
    return go;
}

Text* MakeText(Scene& s, GameObject* parent, std::shared_ptr<Graphics::Font> font, const std::string& str,
               float size, Vec2 anchor, Vec2 pivot, Vec2 pos, Vec2 box, TextAlign h, VertAlign v,
               Color color = Color::White()) {
    auto* go = s.Instantiate<GameObject>();
    go->SetParent(parent);
    auto* rt = go->AddComponent<RectTransform>();
    rt->anchorMin = rt->anchorMax = anchor;
    rt->pivot            = pivot;
    rt->anchoredPosition = pos;
    rt->sizeDelta        = box;
    auto* t = go->AddComponent<Text>();
    t->font     = std::move(font);
    t->text     = str;
    t->fontSize = size;
    t->alignH   = h;
    t->alignV   = v;
    t->color    = color;
    t->richText = true;
    return t;
}

class FontScene;

// Логика сцены - в OnUpdate объекта (у Scene нет своего тика).
class Director : public GameObject {
public:
    explicit Director(FontScene* s) : m_Owner(s) {}
    void OnUpdate(float dt) override;
private:
    FontScene* m_Owner;
};

class FontScene : public Scene {
public:
    void OnLoad() override {
        m_Pixel = Assets::LoadFont("fres://Fonts/PixelFont");
        m_Title = Assets::LoadFont("fres://Fonts/Title");     // нет на не-Windows -> PixelFont
        if (!m_Title) m_Title = m_Pixel;
        if (!m_Pixel) { std::printf("FontDemo: PixelFont missing (FontDemo.fres?)\n"); return; }
        // Гибридный шрифт: вместе с ним грузится атлас HudSprites (его текстура).
        m_HudFont = Assets::LoadFont("fres://Hud/HudFont");
        if (!m_HudFont) m_HudFont = m_Pixel;

        // 720 px окна / 22.5 единицы = 32 px на единицу: PixelFont (8 px строка)
        // при fontSize 0.5 - 2 пикселя экрана на пиксель шрифта.
        auto* cam = Camera::CreateOrthographic(*this, 22.5f);
        cam->backgroundColor = Color::Hex(0x1B2338FF);

        // ---------------- Мир ----------------
        MakeBox(*this, { 0.0f, -8.7f }, { 48.0f, 5.4f }, Color::Hex(0x3A4A3AFF), -1);    // земля
        MakeBox(*this, { 0.0f, -5.95f }, { 48.0f, 0.1f }, Color::Hex(0x6E8F5AFF), -1);

        // Табличка: обычный пиксельный текст в мире.
        MakeBox(*this, { 0.0f, 3.5f }, { 15.5f, 1.6f }, Color::Hex(0x2E3A57FF), -1);
        m_WorldPixel.push_back(WorldText(m_Pixel, "Добро пожаловать в Fire2D ★", 0.5f, { 0.0f, 3.5f }));
        m_WorldPixel.push_back(WorldText(m_Pixel, "Строчные рисуются прописными (case_fallback)", 0.5f,
                                         { 0.0f, 1.8f }, Color::Hex(0x9FB4D9FF)));

        // Герой с именем: объект двигается с дробной скоростью, табличка - дочерняя.
        m_Hero = MakeBox(*this, { 0.0f, -5.4f }, { 0.9f, 1.0f }, Color::Hex(0x4FC3F7FF));
        {
            auto* tag = Instantiate<GameObject>();
            tag->SetParent(m_Hero);
            tag->transform.localPosition = { 0.0f, 1.05f, 0.0f };
            auto* t = tag->AddComponent<TextRenderer>();
            t->font = m_Pixel; t->text = "Герой"; t->fontSize = 0.5f;
            t->color = Color::Hex(0xFFE082FF);
            m_WorldPixel.push_back(t);
        }

        // Монетки - спрайт "coin" атласа HudSprites: та же картинка, что цифры HUD.
        if (const auto* coin = Assets::GetSprite("HudSprites/coin")) {
            for (float x : { -4.5f, -1.5f, 2.5f, 5.0f }) {
                auto* go = Instantiate<GameObject>();
                go->transform.SetPosition(Vec2{ x, -5.2f });
                auto* sr = go->AddComponent<SpriteRenderer>();
                sr->SetSprite(*coin);
                sr->size = { 0.5f, 0.5f };                     // 8 px спрайта -> 16 px экрана
                m_Pickups.push_back({ go, x, 0.0f });
            }
        }

        // Манекен для цифр урона.
        MakeBox(*this, { 11.0f, -5.0f }, { 1.2f, 1.8f }, Color::Hex(0xA1665EFF));

        // SDF-вывеска: свободный масштаб и поворот.
        m_Sign = WorldText(m_Title, "Fire2D", 2.2f, { -11.0f, -1.5f }, Color::Hex(0xFFB74DFF));
        WorldText(m_Title, "SDF: любой размер и поворот", 0.6f, { -11.0f, -3.3f }, Color::Hex(0xC5CAE9FF));

        // ---------------- UI ----------------
        auto* canvas = Instantiate<Canvas>();
        canvas->referenceResolution = { 1920.0f, 1080.0f };
        canvas->matchWidthOrHeight  = 1.0f;              // 1280x720 -> масштаб 0.667 (дробный)

        // HUD: 48 canvas-ед. = 6 на пиксель шрифта = 4 px экрана при 720 - чётко.
        m_Hud = MakeText(*this, canvas, m_HudFont, "", 48.0f, { 0, 1 }, { 0, 1 }, { 40, -36 }, { 900, 60 },
                         TextAlign::Left, VertAlign::Top);
        m_UiPixel.push_back(m_Hud);

        MakeText(*this, canvas, m_Title, "Шрифты Fire2D", 84.0f, { 0.5f, 1 }, { 0.5f, 1 }, { 4, -44 },   // тень
                 { 1400, 110 }, TextAlign::Center, VertAlign::Top, Color{ 0, 0, 0, 0.55f });
        MakeText(*this, canvas, m_Title, "Шрифты Fire2D", 84.0f, { 0.5f, 1 }, { 0.5f, 1 }, { 0, -40 },
                 { 1400, 110 }, TextAlign::Center, VertAlign::Top);

        MakeText(*this, canvas, m_Title,
                 "<b>SDF</b> из TTF: <color=#FFD040>цвет</color>, <i>курсив</i>, <size=+16>размер</size>, "
                 "кернинг AV To Ty",
                 40.0f, { 0.5f, 0 }, { 0.5f, 0 }, { 0, 170 }, { 1800, 60 }, TextAlign::Center, VertAlign::Bottom,
                 Color::Hex(0xE8EAF6FF));

        m_Keys = MakeText(*this, canvas, m_Pixel, "", 32.0f, { 0, 0 }, { 0, 0 }, { 40, 40 }, { 1200, 100 },
                          TextAlign::Left, VertAlign::Bottom, Color::Hex(0xB0BEC5FF));
        m_UiPixel.push_back(m_Keys);
        UpdateLabels();

        Instantiate<Director>(this);
    }

    void OnUnload() override {}

    void Tick(float dt) {
        if (!m_Pixel) return;
        m_Time += dt;

        if (Input::IsKeyPressed(Input::Key::Num1)) {
            g_PixelSnap = !g_PixelSnap;
            for (auto* t : m_WorldPixel) t->pixelSnap = g_PixelSnap;
            for (auto* t : m_UiPixel)    t->pixelSnap = g_PixelSnap;
            UpdateLabels();
        }
        if (Input::IsKeyPressed(Input::Key::Num2)) { m_Bold = !m_Bold; UpdateLabels(); }
        if (Input::IsKeyPressed(Input::Key::Num3)) {
            m_LowRes = !m_LowRes;
            if (m_LowRes) GetApplication()->SetRenderResolution(640, 360);
            else          GetApplication()->SetRenderResolution(0, 0);
            UpdateLabels();
        }

        // Герой: медленно и с дробной скоростью - имя над ним остаётся ровным.
        const float heroX = 6.0f * std::sin(m_Time * 0.45f);
        m_Hero->transform.SetPosition(Vec2{ heroX, -5.4f });

        // Монетки покачиваются; герой подбирает - счётчик HUD (тот же атлас) растёт.
        for (auto& p : m_Pickups) {
            if (p.respawn > 0.0f) {
                if ((p.respawn -= dt) <= 0.0f) p.go->SetActive(true);
                continue;
            }
            p.go->transform.SetPosition(Vec2{ p.x, -5.15f + 0.12f * std::sin(m_Time * 3.0f + p.x) });
            if (std::fabs(heroX - p.x) < 0.5f) {
                p.go->SetActive(false);
                p.respawn = 3.0f;
                ++m_Coins;
                UpdateLabels();
            }
        }

        // SDF-вывеска покачивается и "дышит".
        m_Sign->gameObject->transform.SetRotation2D(0.25f * std::sin(m_Time * 0.8f));
        const float pulse = 1.0f + 0.08f * std::sin(m_Time * 2.3f);
        m_Sign->gameObject->transform.localScale = { pulse, pulse, 1.0f };

        // Урон по манекену.
        m_HitTimer -= dt;
        if (m_HitTimer <= 0.0f) {
            m_HitTimer = 0.45f;
            const bool crit  = RandomRange(0, 4) == 0;
            const int  dmg   = crit ? RandomRange(40, 99) : RandomRange(3, 25);
            const Vec2 at    = Vec2{ 11.0f + 0.1f * float(RandomRange(-6, 6)), -3.6f };
            Instantiate<DamageNumber>(m_Pixel, (crit ? "Крит -" : "-") + std::to_string(dmg),
                                      crit ? Color::Hex(0xFFD54FFF) : Color::Hex(0xFF6E6EFF),
                                      crit ? 0.75f : 0.5f, at);
            if (crit) { m_Hearts = m_Hearts > 1 ? m_Hearts - 1 : 3; ++m_Crits; }
            UpdateLabels();
        }
    }

private:
    TextRenderer* WorldText(std::shared_ptr<Graphics::Font> font, const std::string& s, float size, Vec2 pos,
                            Color color = Color::White()) {
        auto* go = Instantiate<GameObject>();
        go->transform.SetPosition(pos);
        auto* t = go->AddComponent<TextRenderer>();
        t->font = std::move(font); t->text = s; t->fontSize = size; t->color = color;
        return t;
    }

    void UpdateLabels() {
        // ♥ и ● - спрайты атласа HudSprites, ★ - отдельная картинка (глифы
        // HudFont с разных страниц, одна строка): цвет текста их умножает -
        // потерянное сердце просто затемняем тегом <color>.
        std::string hearts;
        for (int i = 0; i < 3; ++i) hearts += i < m_Hearts ? "♥" : "<color=#FFFFFF40>♥</color>";
        char coins[16];
        std::snprintf(coins, sizeof coins, "%03d", m_Coins);
        const std::string hud = hearts + "  ●" + coins + "  ★" + std::to_string(m_Crits);
        m_Hud->text = m_Bold ? "<b>" + hud + "</b>" : hud;

        m_Keys->text = std::string("1 - pixel snap: ") + (g_PixelSnap ? "вкл" : "выкл") +
                       "\n2 - жирный HUD: " + (m_Bold ? "вкл" : "выкл") +
                       "\n3 - разрешение: " + (m_LowRes ? "640x360" : "окно");
    }

    struct Pickup { GameObject* go; float x; float respawn; };

    std::shared_ptr<Graphics::Font> m_Pixel, m_Title, m_HudFont;
    std::vector<Pickup>        m_Pickups;
    std::vector<TextRenderer*> m_WorldPixel;
    std::vector<Text*>         m_UiPixel;
    GameObject*   m_Hero  = nullptr;
    TextRenderer* m_Sign  = nullptr;
    Text*         m_Hud   = nullptr;
    Text*         m_Keys  = nullptr;
    float m_Time = 0.0f, m_HitTimer = 0.3f;
    int   m_Coins = 0, m_Hearts = 3, m_Crits = 0;
    bool  m_Bold = false, m_LowRes = false;
};

void Director::OnUpdate(float dt) { m_Owner->Tick(dt); }

class FontDemo : public Application {
public:
    FontDemo() : Application(WindowDesc{ "Fire2D - FontDemo (bitmap / sdf / hybrid fonts)", 1280, 720 }) {}

    void OnInit() override {
        Assets::MountFres("FontDemo.fres");
        LoadScene(std::make_unique<FontScene>());
    }
};

} // namespace

int main(int, char**) {
    FontDemo demo;
    demo.Run();
    return 0;
}
